// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

#include <QApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QImage>
#include <QSysInfo>
#include <QUrl>
#include <QWidget>
#include <QWindow>
#include <QtConcurrentRun>

#include "common/crash_record.h"
#include "common/logging.h"
#include "core/core.h"
#include "core/debugger/nx2_report_parts.h"
#include "lichii/automatic_reports_dialog.h"
#include "lichii/bug_report_dialog.h"
#include "lichii/bug_reporter.h"
#include "lichii/sent_reports.h"
#include "lichii/spotlight/big_picture.h"
#include "video_core/renderer_base.h"
#include "video_core/video_core.h"

using BugReports::Update;
using Core::Nx2Debug::BugBundle;
using Core::Nx2Debug::FreezeEvent;
using Core::Nx2Debug::FreezeKind;
using Core::Nx2Debug::FreezeWatch;

namespace {

/// How long the player can stop an automatic report, and sees that one was sent before the next
constexpr int CardSeconds = 8;

std::filesystem::path CrashDirectory() {
    return BugReports::DefaultQueueDirectory() / "crashes";
}

void RemoveRecord(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::remove(path, error);
}

QString WhatHappened(const BugReports::AutomaticReport& report) {
    const QString game = QString::fromStdString(report.title);
    if (report.body.value("kind", "") == "launch_failed") {
        return game.isEmpty() ? BugReporter::tr("The game didn’t start")
                              : BugReporter::tr("%1 didn’t start").arg(game);
    }
    return BugReporter::tr("%1 crashed").arg(game.isEmpty() ? QStringLiteral("Cherimoya") : game);
}

u64 ProgramIdFromReport(const BugReports::AutomaticReport& report) {
    if (!report.body.contains("game")) {
        return 0;
    }
    const auto& game = report.body["game"];
    if (!game.is_object() || !game.contains("program_id") || !game["program_id"].is_string()) {
        return 0;
    }
    try {
        return std::stoull(game["program_id"].get<std::string>(), nullptr, 16);
    } catch (...) {
        return 0;
    }
}

} // namespace

BugReporter::BugReporter(Core::System& system_, QWidget* area_, QWidget* window_, Answer answer,
                         bool nightly)
    : QObject(window_), system{system_}, area{area_}, window{window_},
      server{BugReports::BuiltInServer()}, card{new BugReportCard(area_, window_)} {
    connect(&writer, &QFutureWatcher<Written>::finished, this, &BugReporter::OnWritten);
    connect(&server_check, &QFutureWatcher<BugReports::ServerStatus>::finished, this, [this] {
        server_status = server_check.result();
        if (dialog) {
            dialog->SetSizeLimit(std::min(BugBundle::UPLOAD_SIZE_LIMIT, server_status.max_bytes));
            dialog->SetServerMessage(QString::fromStdString(server_status.message));
        }
    });
    connect(card, &BugReportCard::OpenFolderRequested, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(
            QString::fromStdU16String(BugBundle::DefaultDirectory().generic_u16string())));
    });
    connect(card, &BugReportCard::ReportRequested, this, &BugReporter::Open);
    const auto dismiss_card = [this] {
        if (shown && shown->name.empty()) {
            DropShown();
        } else {
            card->hide();
        }
    };
    connect(card, &BugReportCard::SafeModeRequested, this, [this, dismiss_card] {
        const auto target = card_target;
        dismiss_card();
        emit SafeModeRequested(target.program_id, target.title, target.game_path);
    });
    connect(card, &BugReportCard::ResetSettingsRequested, this, [this, dismiss_card] {
        const auto target = card_target;
        dismiss_card();
        emit ResetGameSettingsRequested(target.program_id, target.title, target.game_path);
    });
    ticker.setInterval(1000);
    connect(&ticker, &QTimer::timeout, this, &BugReporter::Tick);
    connect(card, &BugReportCard::ViewRequested, this, &BugReporter::ViewAutomatic);
    facts.system = QSysInfo::productType().toStdString();
    facts.system_version = QSysInfo::productVersion().toStdString();
    facts.kernel_version = QSysInfo::kernelVersion().toStdString();
    Common::CrashRecord::InstallHandlers();
    if (BugReports::WatchesForFreezes()) {
        freeze_watch = std::make_unique<FreezeWatch>([this](const FreezeWatch::Notice& notice) {
            QMetaObject::invokeMethod(
                this, [this, notice] { OnFreeze(notice); }, Qt::QueuedConnection);
        });
        connect(&heartbeat, &QTimer::timeout, this, [this] {
            freeze_watch->Beat();
            // The compositor may not take pictures of a window that nobody sees.
            const QWindow* const game = area->window()->windowHandle();
            if (area->window()->isMinimized() || !game || !game->isExposed()) {
                hidden_window.Begin();
            } else {
                hidden_window.End();
            }
        });
        heartbeat.start(1000);
        stall_watch = std::make_unique<Core::Nx2Debug::StallWatch>(system);
        VideoCore::g_reports_bad_commands.store(true, std::memory_order_relaxed);
    }
    if (server.empty()) {
        return;
    }
    connect(card, &BugReportCard::CancelRequested, this, &BugReporter::Cancel);
    connect(card, &BugReportCard::RetryRequested, this, [this] {
        card->ShowPreparing();
        queue->Retry(followed);
    });
    queue = std::make_unique<BugReports::Queue>(
        BugReports::Queue::Options{.server = server,
                                   .directory = BugReports::DefaultQueueDirectory(),
                                   .automatic = answer.on && BugReports::CanReportAutomatically()},
        [this](const Update& update) {
            QMetaObject::invokeMethod(
                this, [this, update] { OnUpdate(update); }, Qt::QueuedConnection);
        });
    news = new ReportNews(server, BugReports::DefaultQueueDirectory(),
                          {.nightly = nightly, .running = BugReports::RunningBuild()}, this);
    connect(card, &BugReportCard::FixedClosed, news, &ReportNews::CloseFixed);
    connect(card, &BugReportCard::StillHappensRequested, this, [this] {
        news->StillHappens(fixed_report);
        news->CloseFixed();
    });
    connect(card, &BugReportCard::SeeReportsRequested, this, [this] {
        card->hide();
        news->CloseFixed();
        SeeReport(fixed_report);
    });
    connect(card, &BugReportCard::NoticeRead, this, &BugReporter::NoticeRead);
    connect(card, &BugReportCard::SettingsRequested, this, &BugReporter::SeeReportsRequested);
    connect(news, &ReportNews::Changed, this, [this] {
        const auto* const fixed = news->Find(fixed_report);
        if (!card->isVisible() || !card->IsAboutFixes() || !fixed || !fixed->still_happens) {
            return;
        }
        card->ShowThanks((fixed->still_happens_told
                              ? tr("We can see that it still happens in this version.")
                          : news->State().offline ? tr("Cherimoya tells us when you’re back online.")
                                                  : tr("Cherimoya is telling us now.")) +
                         QLatin1Char(' ') + ReportText::HelpMore(*news));
    });
    SetAutomatic(answer);
}

BugReporter::~BugReporter() {
    Close();
}

void BugReporter::Open() {
    if (dialog) {
        if (dialog->isVisible()) {
            dialog->Present();
        }
        return;
    }
    if (writing) {
        card->show();
        return;
    }
    const bool can_send = CanSend();
    const bool game = system.IsPoweredOn();
    dialog = new BugReportDialog(
        {.can_send = can_send,
         .game = game,
         .size_limit = std::min(BugBundle::UPLOAD_SIZE_LIMIT, server_status.max_bytes)},
        area, window);
    ManualReport next{.stop = std::make_shared<std::atomic<bool>>(false),
                .cancelled = std::make_shared<std::atomic<bool>>(false)};
    next.bundle = std::make_shared<BugBundle>(
        system, BugBundle::Options{
                    .trigger = "ui", .on_screenshot = [panel = dialog](const std::vector<u8>& png) {
                        const auto image =
                            QImage::fromData(png.data(), static_cast<int>(png.size()));
                        QMetaObject::invokeMethod(
                            QCoreApplication::instance(),
                            [panel, image] {
                                if (panel) {
                                    panel->SetScreenshot(image);
                                }
                            },
                            Qt::QueuedConnection);
                    }});
    next.capture = QtConcurrent::run([bundle = next.bundle, stop = next.stop] {
        try {
            bundle->Capture(*stop);
            return QString{};
        } catch (const std::exception& failure) {
            return QString::fromStdString(failure.what());
        }
    });
    captures.addFuture(next.capture);
    report = std::move(next);
    followed.clear();
    if (shown && shown->name.empty()) {
        pending.push_front(std::move(*shown));
    }
    shown.reset();
    card->hide();
    if (can_send && !server_check.isRunning()) {
        server_check.setFuture(QtConcurrent::run(BugReports::AskServer, server));
    }

    connect(dialog, &BugReportDialog::Submitted, this, &BugReporter::Submit);
    connect(dialog, &QDialog::rejected, this, [this] {
        if (report) {
            report->stop->store(true);
            report.reset();
        }
    });
    connect(dialog, &QDialog::finished, this, [this] {
        if (auto* const modal = QApplication::activeModalWidget();
            modal && modal->parentWidget() == area) {
            modal->activateWindow();
            return;
        }
        window->activateWindow();
        if (area->isVisible()) {
            area->setFocus();
        }
    });
    dialog->Present();
}

void BugReporter::StopCapture() {
    if (report) {
        report->stop->store(true);
    }
}

void BugReporter::Close() {
    heartbeat.stop();
    hidden_window.End();
    freeze_watch.reset();
    stall_watch.reset();
    if (dialog) {
        dialog->reject();
    }
    StopCapture();
    writer.waitForFinished();
    if (writing && report && report->cancelled->load() && writer.result().queued) {
        queue->Cancel(writer.result().result.path);
    }
    writing = false;
    captures.waitForFinished();
    ticker.stop();
    card->hide();
    fixed_waits = false;
    delete std::exchange(news, nullptr);
    queue.reset();
}

void BugReporter::Submit(const QString& description, bool send) {
    report->description = description.toStdString();
    report->send = send;
    card->ShowPreparing();
    Write(send ? std::min(BugBundle::UPLOAD_SIZE_LIMIT, server_status.max_bytes)
               : BugBundle::DEFAULT_SIZE_LIMIT);
}

void BugReporter::Cancel() {
    if (shown) {
        DropShown();
        return;
    }
    // While the ZIP is written, the queue may not have it yet: then OnWritten cancels it there.
    if (writing && report) {
        report->cancelled->store(true);
        card->ShowCancelled();
    }
    queue->Cancel(followed);
}

void BugReporter::Write(u64 size_limit) {
    writing = true;
    writer.setFuture(QtConcurrent::run([this, job = *report, size_limit] {
        Written written;
        QFuture<QString> capture = job.capture;
        written.error = capture.result();
        if (!written.error.isEmpty()) {
            return written;
        }
        try {
            written.result = job.bundle->Write(job.description, size_limit);
            if (job.send && !job.cancelled->load()) {
                // Posted before the queue can post an update of this report.
                QMetaObject::invokeMethod(
                    this,
                    [this, path = written.result.path, bytes = written.result.bytes,
                     cancelled = job.cancelled] {
                        followed = path;
                        if (!cancelled->load()) {
                            card->ShowSending({}, 0, bytes, card->isVisible());
                        }
                    },
                    Qt::QueuedConnection);
                queue->Add(written.result.path, BugReports::Summary(written.result.manifest));
                written.queued = true;
            }
        } catch (const std::exception& failure) {
            written.error = QString::fromStdString(failure.what());
        }
        return written;
    }));
}

void BugReporter::OnWritten() {
    const Written written = writer.result();
    writing = false;
    if (report && report->cancelled->load()) {
        // Without it in the queue, this forgets the larger ZIP the server refused.
        queue->Cancel(written.queued ? written.result.path : followed);
        if (!written.queued) {
            report.reset();
        }
        return;
    }
    if (!written.error.isEmpty()) {
        card->ShowFailed(tr("The report could not be written: %1").arg(written.error), false);
        report.reset();
        return;
    }
    if (!report || report->send) {
        return;
    }
    report.reset();
    const auto& result = written.result;
    QString text = tr("A ZIP of %1 MiB is on this PC. Send it only to the Cherimoya maintainers.")
                       .arg(static_cast<double>(result.bytes) / (1 << 20), 0, 'f', 1);
    if (!CanSend()) {
        text.prepend(tr("This build can’t send reports.") + QLatin1Char(' '));
    }
    if (!result.frame_error.empty()) {
        text += QLatin1Char('\n') +
                tr("No frame capture: %1.").arg(QString::fromStdString(result.frame_error));
    }
    if (!result.dropped.empty()) {
        text += QLatin1Char('\n') + tr("Some files were left out to keep it small.");
    }
    card->ShowSaved(text);
}

void BugReporter::SetAutomatic(Answer answer) {
    const bool can_report = queue && BugReports::CanReportAutomatically();
    if (!can_report) {
        automatic = false;
        return;
    }
    automatic = answer.on;
    knows_numbers = answer.knows_numbers;
    if (automatic) {
        if (NoticeWaits()) {
            ticker.start();
        }
        if (facts.in_game) {
            Common::CrashRecord::SetContext(
                BugReports::SessionContext(facts, game_target.game_path.toStdString()));
            Common::CrashRecord::Enable(CrashDirectory());
        }
        return;
    }
    if (card->IsNotice()) {
        card->hide();
    }
    automatic = false;
    queue->CancelAutomatic();
    for (auto& entry : pending) {
        entry.automatic_report = false;
    }
    if (shown) {
        if (shown->name.empty()) {
            Pending recovery = static_cast<const Pending&>(*shown);
            recovery.automatic_report = false;
            pending.push_front(std::move(recovery));
            card->hide();
            shown.reset();
        } else {
            DropShown();
        }
    }
    if (!pending.empty()) {
        ticker.start();
    }
}

void BugReporter::SetGame(u64 program_id, std::string title, std::string version,
                          std::string gpu, std::string game_path) {
    facts.in_game = true;
    if (news && card->IsAboutFixes()) {
        // It is back when the game closes.
        card->hide();
        fixed_waits = true;
    }
    // So is this one, which the player hasn't read.
    if (card->IsNotice()) {
        card->hide();
    }
    if (numbers_notice) {
        numbers_notice->disconnect(this);
        numbers_notice->close();
    }
    facts.program_id = program_id;
    facts.game_title = std::move(title);
    facts.game_version = std::move(version);
    facts.gpu = std::move(gpu);
    facts.gpu_driver.clear();
    facts.gpu_api.clear();
    facts.vtx_hle_active.reset();
    if (system.IsPoweredOn()) {
        auto& renderer = system.Renderer();
        const auto& device = renderer.GetDeviceInfo();
        facts.gpu = device.model;
        facts.gpu_driver = device.driver;
        facts.gpu_api = device.api_version;
        facts.vtx_hle_active = Core::Nx2Debug::VtxHleActive(renderer);
    }
    game_target.program_id = program_id;
    game_target.title = QString::fromStdString(facts.game_title);
    game_target.game_path = QString::fromStdString(game_path);
    if (game_target.title.isEmpty() && !game_target.game_path.isEmpty()) {
        game_target.title = QFileInfo(game_target.game_path).fileName();
    }
    Common::CrashRecord::SetContext(
        BugReports::SessionContext(facts, game_target.game_path.toStdString()));
    Common::CrashRecord::Enable(CrashDirectory());
}

void BugReporter::ClearGame() {
    Common::CrashRecord::Disable();
    if (card->IsNotice()) {
        card->hide();
    }
    if (numbers_notice) {
        numbers_notice->disconnect(this);
        numbers_notice->close();
    }
    facts.in_game = false;
    facts.program_id = 0;
    facts.game_title.clear();
    facts.game_version.clear();
    facts.gpu.clear();
    facts.gpu_driver.clear();
    facts.gpu_api.clear();
    game_target = {};
    Common::MemoryNumbers::ForgetRefused();
    if (fixed_waits || NoticeWaits()) {
        ticker.start();
    }
    Common::CrashRecord::SetContext(BugReports::SessionContext(facts));
}

BugReporter::RecoveryTarget BugReporter::TargetForReport(
    const BugReports::AutomaticReport& source) const {
    return {.program_id = ProgramIdFromReport(source),
            .title = QString::fromStdString(source.title),
            .game_path = QString::fromStdString(source.path)};
}

void BugReporter::SetCardTarget(const RecoveryTarget& target) {
    card_target = target;
    const bool available =
        target.program_id != 0 || !target.title.isEmpty() || !target.game_path.isEmpty();
    card->SetRecoveryActions(available, available && !system.IsPoweredOn());
}

void BugReporter::ReportCrashes() {
    for (auto& path : BugReports::CrashRecords(CrashDirectory())) {
        if ((shown && shown->record == path) ||
            std::ranges::find(pending, path, &Pending::record) != pending.end()) {
            continue;
        }
        std::ifstream file{path, std::ios::binary};
        const std::string text{std::istreambuf_iterator<char>{file}, {}};
        file.close();
        if (auto found = BugReports::ReadCrashRecord(text)) {
            RecoveryTarget target = TargetForReport(*found);
            AddPending(std::move(*found), std::move(path), std::move(target),
                       automatic && queue != nullptr);
        } else {
            RemoveRecord(path);
        }
    }
    ShowNext();
}

void BugReporter::ReportLaunchFailure(std::string_view reason) {
    RecoveryTarget target = game_target;
    if (target.title.isEmpty()) {
        target.title = QString::fromStdString(facts.game_title);
    }
    if (target.program_id == 0) {
        target.program_id = facts.program_id;
    }
    const auto& start = VideoCore::g_start_failure;
    BugReports::AutomaticReport launch_report = BugReports::LaunchFailure(
        facts, reason,
        {.memory = Common::MemoryNumbers::LastRefusal(),
         .vulkan_error = start.vulkan_error,
         .graphics_cards = start.graphics_cards},
        target.game_path.toStdString());
    AddPending(std::move(launch_report), {}, std::move(target),
               automatic && queue != nullptr);
    ShowNext();
    Common::MemoryNumbers::ForgetRefused();
}

void BugReporter::AddPending(BugReports::AutomaticReport found, std::filesystem::path record,
                             RecoveryTarget target, bool automatic_report) {
    pending.push_back({BugReports::Sendable(std::move(found), knows_numbers), std::move(record),
                       std::move(target), automatic_report});
}

void BugReporter::ShowNext() {
    while (!pending.empty()) {
        const bool free = shown ? shown->settled && shown->seconds == 0 : !card->isVisible();
        if (!free || dialog || writing || QApplication::activeModalWidget()) {
            ticker.start();
            return;
        }
        Pending next = std::move(pending.front());
        pending.pop_front();
        if (next.automatic_report && automatic && queue) {
            if (queue->WasReported(next.report)) {
                RemoveRecord(next.record);
                continue;
            }
            report.reset();
            followed.clear();
            shown = std::make_shared<Shown>();
            static_cast<Pending&>(*shown) = std::move(next);
            shown->seconds = CardSeconds;
            SetCardTarget(shown->target);
            card->ShowReporting(WhatHappened(shown->report), shown->seconds);
            ticker.start();
            return;
        }
        RemoveRecord(next.record);
        shown.reset();
        SetCardTarget(next.target);
        card->ShowRecovery(
            WhatHappened(next.report),
            tr("Try safe mode to start without mods, per-game settings, custom shaders or GPU "
               "layers, or reset this game’s settings."));
        if (!pending.empty()) {
            ticker.start();
        }
        return;
    }
}

void BugReporter::Tick() {
    // The card can't be used behind a modal dialog.
    if (QApplication::activeModalWidget()) {
        return;
    }
    if (shown && shown->seconds > 0) {
        --shown->seconds;
        if (shown->name.empty()) {
            if (card->isVisible()) {
                card->ShowReporting(WhatHappened(shown->report), shown->seconds);
            }
            if (shown->seconds == 0) {
                SendShown();
            }
        }
    }
    ShowNext();
    PresentNotice();
    PresentFixed();
    const bool news_soon = (fixed_waits || NoticeWaits()) && !facts.in_game;
    if (pending.empty() && !news_soon && (!shown || shown->seconds == 0)) {
        ticker.stop();
    }
}

void BugReporter::SendShown() {
    try {
        shown->name = queue->AddAutomatic(shown->report);
        RemoveRecord(shown->record);
    } catch (const std::exception& failure) {
        LOG_ERROR(Frontend, "Automatic report: {}", failure.what());
        card->hide();
        shown.reset();
    }
}

void BugReporter::DropShown() {
    if (shown->name.empty()) {
        RemoveRecord(shown->record);
    } else {
        queue->Cancel(shown->name);
    }
    card->hide();
    shown.reset();
}

void BugReporter::Settle() {
    if (!shown->settled) {
        shown->settled = true;
        shown->seconds = CardSeconds;
        ticker.start();
    }
}

void BugReporter::ViewAutomatic() {
    if (!shown) {
        return;
    }
    auto* const view =
        new AutomaticReportView(shown->report.body, QString::fromStdString(shown->report.title),
                                shown->id, window);
    connect(view, &AutomaticReportView::Deleted, this, [this, item = shown] {
        news->Reload();
        if (shown == item) {
            card->hide();
            shown.reset();
        }
    });
    connect(view, &AutomaticReportView::DeleteRequested, view, [this, view, item = shown] {
        // It may have been sent since the view opened.
        if (!item->id.isEmpty()) {
            DeleteAutomaticReport(view, item->id);
            return;
        }
        if (shown == item) {
            DropShown();
        }
        view->accept();
    });
    view->ShowWithControllerFocus();
}

void BugReporter::DeleteAutomaticReport(AutomaticReportView* view, const QString& id) {
    auto* const watcher = new QFutureWatcher<bool>(view);
    connect(watcher, &QFutureWatcher<bool>::finished, view,
            [view, watcher] { view->SetDeleted(watcher->result()); });
    watcher->setFuture(QtConcurrent::run(BugReports::DeleteSentReport, BugReports::BuiltInServer(),
                                         BugReports::DefaultQueueDirectory(), id.toStdString()));
}

void BugReporter::ShowFixed() {
    if (news && !news->Fixed().empty()) {
        fixed_waits = true;
        ticker.start();
    }
}

bool BugReporter::MayShowNews() const {
    const bool free = !card->isVisible() && pending.empty() && (!shown || shown->seconds == 0);
    const bool covered = Spotlight::IsBigPictureActive() && QApplication::activeModalWidget();
    return free && !covered && !dialog && !writing && may_show_news();
}

bool BugReporter::NoticeWaits() const {
    return automatic && !knows_numbers && !numbers_notice;
}

void BugReporter::PresentNotice() {
    if (!NoticeWaits()) {
        return;
    }
    if (card->IsNotice() && Spotlight::IsBigPictureActive()) {
        // The player opened Big Picture, where a controller can't reach the card.
        card->hide();
    }
    if (!MayShowNews()) {
        return;
    }
    if (!Spotlight::IsBigPictureActive()) {
        shown.reset();
        card->ShowNotice();
        return;
    }
    numbers_notice = new AutomaticReportsNotice(window);
    connect(numbers_notice, &AutomaticReportsNotice::Read, this, &BugReporter::NoticeRead);
    connect(numbers_notice, &AutomaticReportsNotice::SettingsRequested, this,
            &BugReporter::SeeReportsRequested, Qt::QueuedConnection);
    numbers_notice->ShowWithControllerFocus();
}

void BugReporter::NoticeRead() {
    knows_numbers = true;
    emit NumbersTold();
    ticker.start();
}

void BugReporter::PresentFixed() {
    if (!fixed_waits || !MayShowNews()) {
        return;
    }
    fixed_waits = false;
    const auto reports = news->Fixed();
    if (reports.empty()) {
        return;
    }
    fixed_report = reports.size() == 1 ? QString::fromStdString(reports.front().id) : QString{};
    if (!Spotlight::IsBigPictureActive()) {
        shown.reset();
        card->ShowFixed(*news, reports);
        return;
    }
    auto* const message = new FixedReportsDialog(*news, reports, window);
    connect(message, &FixedReportsDialog::SeeRequested, this, &BugReporter::SeeReport);
    message->ShowWithControllerFocus();
}

void BugReporter::SeeReport(const QString& id) {
    if (id.isEmpty()) {
        emit SeeReportsRequested();
        return;
    }
    auto* const view = new SentReportDialog(*news, id, window);
    connect(view, &SentReportDialog::UpdateRequested, this, &BugReporter::UpdateRequested);
    view->ShowWithControllerFocus();
}

void BugReporter::OnFreeze(const FreezeWatch::Notice& notice) {
    const FreezeEvent& event = notice.event;
    if (event.kind == FreezeKind::UiFreeze) {
        return;
    }
    const bool shown_before = event.kind == FreezeKind::Freeze;
    switch (event.what) {
    case FreezeEvent::What::Began: {
        const bool card_in_use = shown && (!shown->settled || shown->seconds != 0);
        // The game may have ended since.
        if (notice.session_start_ns != Common::Nx2Activity::SessionStartNs() ||
            Common::Nx2Activity::CurrentPhase() == Common::Nx2Activity::Phase::None) {
            return;
        }
        if (told_stuck == notice.session_start_ns || dialog || writing || card_in_use ||
            card->isVisible()) {
            return;
        }
        shown.reset();
        told_stuck = notice.session_start_ns;
        const QString game = QString::fromStdString(facts.game_title);
        const int seconds = static_cast<int>(event.waited_ns / 1'000'000'000);
        card_target = game_target;
        const bool available = card_target.program_id != 0 || !card_target.title.isEmpty() ||
                               !card_target.game_path.isEmpty();
        card->SetRecoveryActions(available, false);
        card->ShowStuck(game.isEmpty() ? tr("The game looks stuck")
                                       : tr("%1 looks stuck").arg(game),
                        tr("It has shown nothing new for %1 seconds. You can keep waiting, close "
                           "the game, launch in safe mode or report it.")
                            .arg(seconds));
        return;
    }
    case FreezeEvent::What::Recovered:
        card->ShowMovesAgain(shown_before ? tr("It’s running again")
                                          : tr("It started after all"),
                             shown_before ? tr("Nothing was sent.")
                                          : tr("Some games take long the first time. Nothing was "
                                               "sent."));
        return;
    case FreezeEvent::What::Ended:
        card->HideStuck();
        return;
    }
}

void BugReporter::OnAutomaticUpdate(const Update& update) {
    if (!shown || update.zip != shown->name) {
        return;
    }
    switch (update.state) {
    case Update::State::Sending:
        return;
    case Update::State::Waiting:
        card->ShowWaiting({}, update.problem == Update::Problem::Offline);
        Settle();
        return;
    case Update::State::Sent:
        shown->id = QString::fromStdString(update.id);
        Settle();
        card->ShowReported(shown->report.body.value("kind", "") == "crash" ? tr("Crash reported")
                                                                          : tr("Problem reported"),
                           shown->id);
        return;
    case Update::State::Failed:
    case Update::State::Cancelled:
        card->hide();
        shown.reset();
        return;
    }
}

void BugReporter::OnUpdate(const Update& update) {
    if (update.state == Update::State::Sent && news) {
        news->Reload();
    }
    // An automatic report has no ZIP, so its name has no extension.
    if (!update.zip.has_extension()) {
        OnAutomaticUpdate(update);
        return;
    }
    const bool ours = update.zip == followed;
    const bool cancelled = ours && report && report->cancelled->load();
    const QString id = QString::fromStdString(update.id);
    switch (update.state) {
    case Update::State::Sending:
        if (ours && !cancelled) {
            card->ShowSending(id, update.sent, update.bytes, false);
        }
        return;
    case Update::State::Waiting:
        if (ours && !cancelled) {
            card->ShowWaiting(id, update.problem == Update::Problem::Offline);
        }
        return;
    case Update::State::Cancelled:
        if (ours) {
            card->ShowCancelled();
            // OnWritten still has to see the cancel.
            if (!writing) {
                report.reset();
            }
        }
        return;
    case Update::State::Sent:
    case Update::State::Failed:
        break;
    }
    // Another report's end must not replace the panel or the card of the one being made. Its ID is
    // in Settings.
    if (!ours && (dialog || writing || card->IsBusy())) {
        return;
    }
    if (update.state == Update::State::Sent) {
        if (ours) {
            report.reset();
        }
        card->ShowSent(id);
        return;
    }
    if (cancelled) {
        // OnWritten or the queue ends it.
        return;
    }
    if (ours && report && update.problem == Update::Problem::TooLarge && update.max_bytes != 0 &&
        !report->shrunk) {
        report->shrunk = true;
        Write(update.max_bytes);
        return;
    }
    followed = update.zip;
    const QString kept = tr("The ZIP is still on this PC.");
    switch (update.problem) {
    case Update::Problem::TooLarge:
        card->ShowFailed(tr("It’s larger than the server takes.") + QLatin1Char(' ') + kept, false);
        break;
    case Update::Problem::Expired:
        card->ShowFailed(tr("It didn’t get through for a week.") + QLatin1Char(' ') + kept, true);
        break;
    case Update::Problem::FileGone:
        card->ShowFailed(tr("Its ZIP was moved, changed or deleted."), false);
        break;
    default:
        card->ShowFailed(tr("The server refused it.") + QLatin1Char(' ') + kept, true);
        break;
    }
}
