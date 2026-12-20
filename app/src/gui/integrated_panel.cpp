#include "process_panel.h"
#include "thread_pool_panel.h"
#include "batch_panel.h"
#include <QMessageBox>

#include "gui/integrated_panel.h"

#include <QCoreApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QTextEdit>
#include <QFileDialog>
#include <QScrollArea>
#include <QTimer>
#include <QMetaObject>
#include <QDir>

#include <exception>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace g9
{

IntegratedPanel::IntegratedPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);

    auto *title = new QLabel(
        "Group Integration - Parallel Image Pipeline");

    title->setObjectName("moduleTitle");
    layout->addWidget(title);

    auto *description = new QLabel(
        "Process Engine -> Thread Pool -> Batch Pipeline "
        "-> Process Engine");

    description->setWordWrap(true);
    layout->addWidget(description);

    auto *operations = new QLabel(
        "Grayscale | Brightness +25 | Blur radius 2");

    layout->addWidget(operations);

    auto *form = new QFormLayout;

    selectButton_ = new QPushButton("Select Images");
    outputButton_ = new QPushButton("Select Output Folder");

    inputLabel_ = new QLabel("No images selected");
    outputLabel_ = new QLabel("No output folder selected");
    outputLabel_->setWordWrap(true);

    form->addRow(selectButton_, inputLabel_);
    form->addRow(outputButton_, outputLabel_);

    layout->addLayout(form);

    auto *buttons = new QHBoxLayout;

    startButton_ = new QPushButton("Start Integrated Pipeline");
    stopButton_ = new QPushButton("Cancel Group");
    pauseButton_ = new QPushButton("Pause Group");
    resumeButton_ = new QPushButton("Resume Group");

    pauseButton_->setStyleSheet(
        "background:#d97706;color:white;"
        "padding:12px;border-radius:7px;font-weight:bold;");

    resumeButton_->setStyleSheet(
        "background:#2563eb;color:white;"
        "padding:12px;border-radius:7px;font-weight:bold;");

    pauseButton_->setEnabled(false);
    resumeButton_->setEnabled(false);

    startButton_->setStyleSheet(
        "background:#087f78;color:white;"
        "padding:12px;border-radius:7px;font-weight:bold;");

    stopButton_->setStyleSheet(
        "background:#b91c1c;color:white;"
        "padding:12px;border-radius:7px;font-weight:bold;");

    stopButton_->setEnabled(false);

    buttons->addWidget(startButton_);
    buttons->addWidget(pauseButton_);
    buttons->addWidget(resumeButton_);
    buttons->addWidget(stopButton_);

    layout->addLayout(buttons);

    auto *stats = new QFormLayout;

    statusLabel_ = new QLabel("Ready");
    pgidLabel_ = new QLabel("-");
    groupStateLabel_ = new QLabel("Idle");
    activeWorkersLabel_ = new QLabel("0");
    processLabel_ = new QLabel("Waiting");
    threadLabel_ = new QLabel("Waiting");
    batchLabel_ = new QLabel("Waiting");
    summaryLabel_ = new QLabel("Not received");
    timeLabel_ = new QLabel("0.000 seconds");

    stats->addRow("Pipeline status:", statusLabel_);
    stats->addRow("Process Group ID:", pgidLabel_);
    stats->addRow("Group state:", groupStateLabel_);
    stats->addRow("Active image worker processes:", activeWorkersLabel_);
    stats->addRow("Process Engine:", processLabel_);
    stats->addRow("Thread Pool:", threadLabel_);
    stats->addRow("Batch Pipeline:", batchLabel_);
    stats->addRow("FIFO summary:", summaryLabel_);
    stats->addRow("Total execution time:", timeLabel_);

    layout->addLayout(stats);

    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setValue(0);

    layout->addWidget(progress_);

    layout->addWidget(
        new QLabel("Live FIFO Communication and Results"));

    log_ = new QTextEdit;
    log_->setReadOnly(true);
    log_->setMinimumHeight(220);

    log_->setStyleSheet(
        "background:#142238;color:#d9f5ed;"
        "font-family:monospace;border-radius:8px;");

    layout->addWidget(log_);

    scroll->setWidget(content);
    outer->addWidget(scroll);

    connect(selectButton_, &QPushButton::clicked,
            this, &IntegratedPanel::selectImages);

    connect(outputButton_, &QPushButton::clicked,
            this, &IntegratedPanel::selectOutput);

    connect(startButton_, &QPushButton::clicked,
            this, &IntegratedPanel::startProcessing);

    connect(stopButton_, &QPushButton::clicked,
            this, &IntegratedPanel::stopProcessing);

    connect(pauseButton_, &QPushButton::clicked,
            this, &IntegratedPanel::pauseProcessing);

    connect(resumeButton_, &QPushButton::clicked,
            this, &IntegratedPanel::resumeProcessing);

    timer_ = new QTimer(this);

    connect(timer_, &QTimer::timeout,
            this, &IntegratedPanel::pollStatus);

    timer_->start(100);
}

IntegratedPanel::~IntegratedPanel()
{
    timer_->stop();

    if (pipeline_)
        pipeline_->requestStop();

    if (background_.joinable())
        background_.join();
}

void IntegratedPanel::selectImages()
{
    auto files = QFileDialog::getOpenFileNames(
        this,
        "Select Input Images",
        QDir::homePath(),
        "Images (*.png *.jpg *.jpeg *.bmp)");

    if (!files.isEmpty())
    {
        images_ = files;

        inputLabel_->setText(
            QString("%1 images selected")
                .arg(images_.size()));
    }
}

void IntegratedPanel::selectOutput()
{
    auto folder = QFileDialog::getExistingDirectory(
        this,
        "Select Output Folder",
        QDir::homePath());

    if (!folder.isEmpty())
    {
        outputFolder_ = folder;
        outputLabel_->setText(folder);
    }
}

void IntegratedPanel::startProcessing()
{
    if (running_.load())
        return;

    // Reject another module start while a batch is active.
    auto *root = window();

    bool anotherModuleRunning = false;

    for (auto *widget : root->findChildren<QWidget *>())
    {
        if (auto *panel = dynamic_cast<ProcessPanel *>(widget))
            anotherModuleRunning |= panel->isRunning();
    }

    for (auto *widget : root->findChildren<QWidget *>())
    {
        if (auto *panel = dynamic_cast<ThreadPoolPanel *>(widget))
            anotherModuleRunning |= panel->isRunning();
    }

    for (auto *widget : root->findChildren<QWidget *>())
    {
        if (auto *panel = dynamic_cast<BatchPanel *>(widget))
            anotherModuleRunning |= panel->isRunning();
    }

    if (anotherModuleRunning)
    {
        QMessageBox::warning(
            this,
            "Module Busy",
            "Wait for the active module to finish first.");
        return;
    }


    if (images_.isEmpty() || outputFolder_.isEmpty())
    {
        statusLabel_->setText(
            "Select images and output folder first.");

        return;
    }

    if (background_.joinable())
        background_.join();

    pipeline_ =
        std::make_unique<integration::IntegratedPipeline>();

    report_ = {};
    processCount_ = 0;
    threadCount_ = 0;

    log_->clear();
    progress_->setValue(0);

    statusLabel_->setText("Running");
    pgidLabel_->setText("-");
    groupStateLabel_->setText("Initializing");
    activeWorkersLabel_->setText("0");
    processLabel_->setText("Waiting");
    threadLabel_->setText("Waiting");
    batchLabel_->setText("Waiting");
    summaryLabel_->setText("Not received");
    timeLabel_->setText("Processing...");

    running_.store(true);
    finished_.store(false);

    startButton_->setEnabled(false);
    stopButton_->setEnabled(true);
    selectButton_->setEnabled(false);
    outputButton_->setEnabled(false);

    const auto images = images_;
    const auto output = outputFolder_;

    const auto helpers =
        QCoreApplication::applicationDirPath();

    background_ = std::thread(
        [this, images, output, helpers]()
        {
            try
            {
                report_ = pipeline_->run(
                    images,
                    output,
                    helpers,
                    [this](const QString &message)
                    {
                        QMetaObject::invokeMethod(
                            this,
                            [this, message]()
                            {
                                appendLog(message);
                            },
                            Qt::QueuedConnection);
                    });
            }
            catch (const std::exception &e)
            {
                report_.error =
                    QString::fromUtf8(e.what());
            }

            finished_.store(true);
        });
}

void IntegratedPanel::stopProcessing()
{
    if (!running_.load() || !pipeline_)
        return;

    statusLabel_->setText("Cancelling safely...");
    pauseButton_->setEnabled(false);
    resumeButton_->setEnabled(false);
    stopButton_->setEnabled(false);

    pipeline_->requestStop();
}

void IntegratedPanel::pauseProcessing()
{
    if (pipeline_ && running_.load() && pipeline_->pause())
    {
        statusLabel_->setText("Paused");
        appendLog("GROUP CONTROL: SIGSTOP sent.");
        updateGroupStatus();
    }
}

void IntegratedPanel::resumeProcessing()
{
    if (pipeline_ && running_.load() && pipeline_->resume())
    {
        statusLabel_->setText("Running");
        appendLog("GROUP CONTROL: SIGCONT sent.");
        updateGroupStatus();
    }
}

void IntegratedPanel::updateGroupStatus()
{
    if (!pipeline_ || !running_.load())
        return;

    const auto pgid = pipeline_->processGroupId();
    const auto state = pipeline_->groupState();

    pgidLabel_->setText(
        pgid > 1
        ? QString::number(static_cast<qlonglong>(pgid))
        : QString("-"));

    QString text;

    switch (state)
    {
        case group::GroupState::Idle:
            text = "Idle";
            break;
        case group::GroupState::Running:
            text = "Running";
            break;
        case group::GroupState::Paused:
            text = "Paused";
            break;
        case group::GroupState::Cancelled:
            text = "Cancelled";
            break;
    }

    groupStateLabel_->setText(text);

    pauseButton_->setEnabled(
        stopButton_->isEnabled() &&
        state == group::GroupState::Running);

    resumeButton_->setEnabled(
        stopButton_->isEnabled() &&
        state == group::GroupState::Paused);

    int count = 0;

    if (pgid > 1)
    {
        QDir proc("/proc");

        const auto entries = proc.entryList(
            QDir::Dirs | QDir::NoDotAndDotDot);

        for (const auto &entry : entries)
        {
            bool ok = false;
            int pid = entry.toInt(&ok);

            if (!ok || pid <= 1 || pid == pgid)
                continue;

            if (getpgid(pid) != pgid)
                continue;

            std::ifstream comm(
                "/proc/" + std::to_string(pid) + "/comm");

            std::string name;
            std::getline(comm, name);

            if (name != "image_worker")
                continue;

            std::ifstream status(
                "/proc/" + std::to_string(pid) + "/status");

            std::string line;

            while (std::getline(status, line))
            {
                if (line.rfind("State:", 0) == 0)
                {
                    std::istringstream stateLine(
                        line.substr(6));

                    char code = '?';
                    stateLine >> code;

                    if (code != 'Z' && code != 'X' &&
                        code != '?')
                        ++count;

                    break;
                }
            }
        }
    }

    activeWorkersLabel_->setText(
        QString::number(count));
}

void IntegratedPanel::requestShutdown()
{
    stopProcessing();
}

void IntegratedPanel::appendLog(const QString &message)
{
    log_->append(message.toHtmlEscaped());

    if (message.startsWith("MODULE 1:"))
        processLabel_->setText("Running");

    if (message.startsWith("FIFO 1:"))
    {
        ++processCount_;

        processLabel_->setText(
            QString("%1 images transferred")
                .arg(processCount_));

        if (!images_.isEmpty())
            progress_->setValue(
                33 * processCount_ / images_.size());
    }

    if (message.startsWith("MODULE 2:"))
        threadLabel_->setText("Running");

    if (message.startsWith("FIFO 2:"))
    {
        ++threadCount_;

        threadLabel_->setText(
            QString("%1 results transferred")
                .arg(threadCount_));

        if (!images_.isEmpty())
            progress_->setValue(
                33 + 33 * threadCount_ / images_.size());
    }

    if (message.startsWith("MODULE 3:"))
        batchLabel_->setText("Running");

    if (message.startsWith("FIFO 3:"))
        summaryLabel_->setText("Received");
}

void IntegratedPanel::pollStatus()
{
    if (!running_.load())
        return;

    updateGroupStatus();

    if (!finished_.load())
        return;

    if (background_.joinable())
        background_.join();

    processLabel_->setText(
        QString("%1 completed")
            .arg(report_.processCompleted));

    threadLabel_->setText(
        QString("%1 completed")
            .arg(report_.threadCompleted));

    batchLabel_->setText(
        QString("%1 completed, %2 verified")
            .arg(report_.batchCompleted)
            .arg(report_.verified));

    summaryLabel_->setText(
        report_.summaryReceived
            ? "Received successfully"
            : "Not received");

    timeLabel_->setText(
        QString::number(report_.totalSeconds, 'f', 3)
        + " seconds");

    if (report_.cancelled)
    {
        statusLabel_->setText("Cancelled safely");
    }
    else if (!report_.error.isEmpty() ||
             report_.failed != 0 ||
             !report_.summaryReceived)
    {
        statusLabel_->setText("Completed with errors");
    }
    else
    {
        statusLabel_->setText("Completed successfully");
        progress_->setValue(100);
    }

    log_->append("\n========== FINAL RESULTS ==========");

    log_->append(
        QString("Submitted: %1").arg(report_.submitted));

    log_->append(
        QString("Verified: %1").arg(report_.verified));

    log_->append(
        QString("Failed or unfinished: %1")
            .arg(report_.failed));

    log_->append(
        QString("FIFO messages: %1")
            .arg(report_.fifoMessages));

    if (!report_.error.isEmpty())
        log_->append(report_.error.toHtmlEscaped());

    for (const auto &path : report_.outputPaths)
        log_->append(path.toHtmlEscaped());

    running_.store(false);

    pauseButton_->setEnabled(false);
    resumeButton_->setEnabled(false);

    groupStateLabel_->setText(
        report_.cancelled ? "Cancelled - cleaned up"
                          : "Idle - cleaned up");

    activeWorkersLabel_->setText("0");
    pgidLabel_->setText("-");

    startButton_->setEnabled(true);
    stopButton_->setEnabled(false);
    selectButton_->setEnabled(true);
    outputButton_->setEnabled(true);
}

} // namespace g9
