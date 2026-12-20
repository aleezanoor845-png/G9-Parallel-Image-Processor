#include "gui/integrated_panel.h"
#include <QTimer>
#include <QApplication>
#include "modules/thread_pool/signal_controller.h"

#include "gui/batch_panel.h"
#include "gui/process_panel.h"
#include "gui/thread_pool_panel.h"
#include "main_window.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace
{

QWidget *createModulePage(const QString &moduleLabel,
                          const QString &title,
                          const QString &description,
                          QWidget *parent)
{
    auto *page = new QWidget(parent);
    page->setObjectName("modulePage");

    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(30, 26, 30, 30);
    pageLayout->setSpacing(12);

    auto *eyebrow = new QLabel(moduleLabel, page);
    eyebrow->setObjectName("eyebrow");

    auto *titleLabel = new QLabel(title, page);
    titleLabel->setObjectName("moduleTitle");

    auto *descriptionLabel = new QLabel(description, page);
    descriptionLabel->setObjectName("moduleDescription");
    descriptionLabel->setWordWrap(true);

    auto *card = new QFrame(page);
    card->setObjectName("foundationCard");

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 22, 24, 22);
    cardLayout->setSpacing(12);

    auto *stageBadge = new QLabel("FOUNDATION STAGE", card);
    stageBadge->setObjectName("stageBadge");
    stageBadge->setAlignment(Qt::AlignCenter);
    stageBadge->setFixedWidth(150);

    auto *cardTitle = new QLabel("Shared interface is ready", card);
    cardTitle->setObjectName("cardTitle");

    auto *cardDescription = new QLabel(
        "This build contains the common Qt window and navigation only. "
        "The module implementation will be added in its own development stage.",
        card);
    cardDescription->setObjectName("cardDescription");
    cardDescription->setWordWrap(true);

    cardLayout->addWidget(stageBadge, 0, Qt::AlignLeft);
    cardLayout->addWidget(cardTitle);
    cardLayout->addWidget(cardDescription);

    pageLayout->addWidget(eyebrow);
    pageLayout->addWidget(titleLabel);
    pageLayout->addWidget(descriptionLabel);
    pageLayout->addSpacing(10);
    pageLayout->addWidget(card);
    pageLayout->addStretch();

    return page;
}

} // namespace

namespace g9
{

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      tabs_(new QTabWidget(this))
{
    setWindowTitle(tr("G9 — Parallel Image Processor"));
    resize(1080, 720);
    setMinimumSize(820, 560);

    auto *central = new QWidget(this);
    central->setObjectName("centralSurface");

    auto *mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto *header = new QWidget(central);
    header->setObjectName("appHeader");

    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(28, 20, 28, 20);
    headerLayout->setSpacing(14);

    auto *logo = new QLabel("G9", header);
    logo->setObjectName("logoMark");
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(48, 48);

    auto *titleBlock = new QWidget(header);
    auto *titleLayout = new QVBoxLayout(titleBlock);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(3);

    auto *appTitle = new QLabel(tr("Parallel Image Processor"), titleBlock);
    appTitle->setObjectName("appTitle");

    auto *appSubtitle = new QLabel(
        tr("CS-325L  ·  Operating Systems Lab"), titleBlock);
    appSubtitle->setObjectName("appSubtitle");

    titleLayout->addWidget(appTitle);
    titleLayout->addWidget(appSubtitle);

    auto *headerBadge = new QLabel(tr("DEVELOPMENT BUILD"), header);
    headerBadge->setObjectName("headerBadge");
    headerBadge->setAlignment(Qt::AlignCenter);

    headerLayout->addWidget(logo);
    headerLayout->addWidget(titleBlock);
    headerLayout->addStretch();
    headerLayout->addWidget(headerBadge);

    tabs_->setObjectName("moduleTabs");
    tabs_->setDocumentMode(true);
    tabs_->setMovable(false);

    tabs_->addTab(
        new ProcessPanel(tabs_),
        tr("Process Engine"));

    tabs_->addTab(
        new ThreadPoolPanel(tabs_),
        tr("Thread Pool"));

    tabs_->addTab(
        new BatchPanel(tabs_),
        tr("Batch Pipeline"));

    auto *integratedPanel = new IntegratedPanel(tabs_);

    tabs_->addTab(
        integratedPanel,
        tr("Group Integration"));

    auto *centralShutdownTimer = new QTimer(this);

    auto *processPanel =
        static_cast<ProcessPanel *>(tabs_->widget(0));

    auto *threadPanel =
        static_cast<ThreadPoolPanel *>(tabs_->widget(1));

    auto *batchPanel =
        static_cast<BatchPanel *>(tabs_->widget(2));

    connect(
        centralShutdownTimer,
        &QTimer::timeout,
        this,
        [this, centralShutdownTimer,
         processPanel, threadPanel, batchPanel, integratedPanel,
         shutdownStarted = false]() mutable
        {
            if (!threadpool::SignalController::shutdownRequested())
                return;

            if (!shutdownStarted)
            {
                shutdownStarted = true;

                statusBar()->showMessage(
                    "SIGINT received - shutting down all modules safely");

                processPanel->requestShutdown();
                threadPanel->requestShutdown();
                batchPanel->requestShutdown();
                integratedPanel->requestShutdown();

                tabs_->setEnabled(false);
            }

            if (!processPanel->isRunning() &&
                !threadPanel->isRunning() &&
                !batchPanel->isRunning() &&
                !integratedPanel->isRunning())
            {
                centralShutdownTimer->stop();

                QApplication::quit();
            }
        });

    centralShutdownTimer->start(100);

    // Prevent conflicting simultaneous module executions.
    auto *moduleSafetyTimer = new QTimer(this);

    connect(
        moduleSafetyTimer,
        &QTimer::timeout,
        this,
        [this, processPanel, threadPanel,
         batchPanel, integratedPanel]()
        {
            if (threadpool::SignalController::shutdownRequested())
                return;

            const bool running[] = {
                processPanel->isRunning(),
                threadPanel->isRunning(),
                batchPanel->isRunning(),
                integratedPanel->isRunning()
            };

            int active = -1;

            for (int i = 0; i < 4; ++i)
            {
                if (running[i])
                {
                    active = i;
                    break;
                }
            }

            for (int i = 0; i < 4; ++i)
            {
                tabs_->setTabEnabled(
                    i, active == -1 || active == i);
            }
        });

    moduleSafetyTimer->start(50);

    mainLayout->addWidget(header);
    mainLayout->addWidget(tabs_, 1);
    setCentralWidget(central);

    statusBar()->showMessage(
        tr("Ready  ·  Parallel Image Processor  ·  No image jobs are being processed"));

    setStyleSheet(R"(
        QMainWindow {
            background: #f3f6fb;
        }

        QWidget#centralSurface {
            background: #f3f6fb;
        }

        QWidget#appHeader {
            background: #142238;
        }

        QLabel#logoMark {
            background: #2dd4bf;
            color: #102033;
            border-radius: 12px;
            font-size: 18px;
            font-weight: 800;
        }

        QLabel#appTitle {
            color: #f8fafc;
            font-size: 20px;
            font-weight: 700;
        }

        QLabel#appSubtitle {
            color: #a9b8ca;
            font-size: 12px;
        }

        QLabel#headerBadge {
            background: #243851;
            color: #b9f3eb;
            border: 1px solid #3a526c;
            border-radius: 10px;
            padding: 8px 12px;
            font-size: 10px;
            font-weight: 700;
        }

        QTabWidget#moduleTabs::pane {
            border: none;
            background: #f3f6fb;
        }

        QTabBar::tab {
            background: #e8edf5;
            color: #53647a;
            border: none;
            border-radius: 8px;
            padding: 11px 18px;
            margin: 16px 4px 8px 4px;
            font-size: 12px;
            font-weight: 600;
        }

        QTabBar::tab:selected {
            background: #ffffff;
            color: #087f78;
        }

        QTabBar::tab:hover:!selected {
            background: #dde6f0;
            color: #26384e;
        }

        QWidget#modulePage {
            background: #f3f6fb;
        }

        QLabel#eyebrow {
            color: #087f78;
            font-size: 10px;
            font-weight: 800;
            letter-spacing: 1px;
        }

        QLabel#moduleTitle {
            color: #17263b;
            font-size: 28px;
            font-weight: 700;
        }

        QLabel#moduleDescription {
            color: #65758a;
            font-size: 13px;
        }

        QFrame#foundationCard {
            background: #ffffff;
            border: 1px solid #e0e7f0;
            border-radius: 14px;
        }

        QLabel#stageBadge {
            background: #e7f7f4;
            color: #087f78;
            border-radius: 8px;
            padding: 7px 9px;
            font-size: 9px;
            font-weight: 800;
        }

        QLabel#cardTitle {
            color: #203149;
            font-size: 17px;
            font-weight: 700;
        }

        QLabel#cardDescription {
            color: #65758a;
            font-size: 12px;
        }

        QStatusBar {
            background: #ffffff;
            color: #5b6b80;
            border-top: 1px solid #e0e7f0;
            font-size: 11px;
        }
    )");
}

} // namespace g9
