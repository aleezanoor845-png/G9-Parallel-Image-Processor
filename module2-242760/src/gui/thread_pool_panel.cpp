#include "process_panel.h"
#include "batch_panel.h"
#include "integrated_panel.h"
#include <QMessageBox>

#include "gui/thread_pool_panel.h"

#include "modules/thread_pool/image_batch_runner.h"
#include "modules/thread_pool/metadata_runner.h"
#include "modules/thread_pool/signal_controller.h"

#include <QApplication>
#include <QCoreApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QTextEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QTimer>
#include <QDateTime>
#include <QMessageBox>
#include <QMetaObject>
#include <QUuid>
#include <QScrollArea>

#include <signal.h>
#include <unistd.h>

namespace g9
{

ThreadPoolPanel::ThreadPoolPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);

    auto *content = new QWidget(scroll);
    scroll->setWidget(content);

    auto *layout = new QVBoxLayout(content);

    auto *title = new QLabel(
        "Module 02 - Thread-Pool Engine");

    title->setStyleSheet(
        "font-size: 24px; font-weight: bold;"
        "color: #17263b;");

    layout->addWidget(title);

    layout->addWidget(new QLabel(
        "Parallel image processing using reusable "
        "POSIX worker threads"));

    auto *config = new QGroupBox(
        "Image Selection and Configuration");

    auto *grid = new QGridLayout(config);

    selectButton_ = new QPushButton("Select Images");
    folderButton_ = new QPushButton("Output Folder");

    imagesLabel_ = new QLabel("No images selected");
    folderLabel_ = new QLabel("No folder selected");

    folderLabel_->setWordWrap(true);

    operationBox_ = new QComboBox;
    operationBox_->addItems(
        {"Grayscale", "Brightness", "Blur"});

    modeBox_ = new QComboBox;
    modeBox_->addItems(
        {"Dynamic Scheduling", "Static Scheduling"});

    workersBox_ = new QSpinBox;
    workersBox_->setRange(2, 16);
    workersBox_->setValue(4);

    parameterBox_ = new QSpinBox;
    parameterBox_->setRange(0, 0);

    grid->addWidget(selectButton_, 0, 0);
    grid->addWidget(imagesLabel_, 0, 1, 1, 3);

    grid->addWidget(folderButton_, 1, 0);
    grid->addWidget(folderLabel_, 1, 1, 1, 3);

    grid->addWidget(new QLabel("Operation:"), 2, 0);
    grid->addWidget(operationBox_, 2, 1);

    grid->addWidget(new QLabel("Parameter:"), 2, 2);
    grid->addWidget(parameterBox_, 2, 3);

    grid->addWidget(new QLabel("Scheduling:"), 3, 0);
    grid->addWidget(modeBox_, 3, 1);

    grid->addWidget(new QLabel("Workers:"), 3, 2);
    grid->addWidget(workersBox_, 3, 3);

    layout->addWidget(config);

    auto *controls = new QHBoxLayout;

    startButton_ = new QPushButton("Start Processing");
    stopButton_ = new QPushButton("Stop Safely");
    refreshButton_ = new QPushButton("Refresh (SIGUSR1)");

    startButton_->setStyleSheet(
        "background: #087f78; color: white;"
        "padding: 9px; font-weight: bold;");

    stopButton_->setStyleSheet(
        "background: #b91c1c; color: white;"
        "padding: 9px;");

    controls->addWidget(startButton_);
    controls->addWidget(stopButton_);
    controls->addWidget(refreshButton_);

    layout->addLayout(controls);

    auto *monitor = new QGroupBox("Live Monitoring");
    auto *stats = new QGridLayout(monitor);

    statusLabel_ = new QLabel("Ready");
    queueLabel_ = new QLabel("0");
    completedLabel_ = new QLabel("0");
    timeLabel_ = new QLabel("0.000 seconds");
    throughputLabel_ = new QLabel("0 images/sec");

    stats->addWidget(new QLabel("Status:"), 0, 0);
    stats->addWidget(statusLabel_, 0, 1);

    stats->addWidget(new QLabel("Queued:"), 0, 2);
    stats->addWidget(queueLabel_, 0, 3);

    stats->addWidget(new QLabel("Completed:"), 1, 0);
    stats->addWidget(completedLabel_, 1, 1);

    stats->addWidget(new QLabel("Time:"), 1, 2);
    stats->addWidget(timeLabel_, 1, 3);

    stats->addWidget(new QLabel("Throughput:"), 2, 0);
    stats->addWidget(throughputLabel_, 2, 1);

    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setValue(0);

    stats->addWidget(progress_, 3, 0, 1, 4);

    layout->addWidget(monitor);

    workerTable_ = new QTableWidget(0, 3);

    workerTable_->setHorizontalHeaderLabels(
        {"Worker", "Completed Jobs", "Pool Status"});

    workerTable_->horizontalHeader()
        ->setSectionResizeMode(QHeaderView::Stretch);

    workerTable_->setMinimumHeight(150);

    layout->addWidget(workerTable_);

    layout->addWidget(new QLabel("Activity Log"));

    log_ = new QTextEdit;
    log_->setReadOnly(true);
    log_->setMinimumHeight(130);

    layout->addWidget(log_);

    timer_ = new QTimer(this);
    timer_->setInterval(100);

    connect(timer_, &QTimer::timeout,
            this, &ThreadPoolPanel::pollStatus);

    connect(selectButton_, &QPushButton::clicked,
            this, &ThreadPoolPanel::selectImages);

    connect(folderButton_, &QPushButton::clicked,
            this, &ThreadPoolPanel::selectOutputFolder);

    connect(startButton_, &QPushButton::clicked,
            this, &ThreadPoolPanel::startProcessing);

    connect(stopButton_, &QPushButton::clicked,
            this, &ThreadPoolPanel::stopProcessing);

    connect(refreshButton_, &QPushButton::clicked,
            this, [this]()
    {
        kill(getpid(), SIGUSR1);
    });

    connect(operationBox_,
            &QComboBox::currentIndexChanged,
            this, [this](int index)
    {
        if (index == 0)
        {
            parameterBox_->setRange(0, 0);
        }
        else if (index == 1)
        {
            parameterBox_->setRange(-255, 255);
            parameterBox_->setValue(40);
        }
        else
        {
            parameterBox_->setRange(1, 10);
            parameterBox_->setValue(2);
        }
    });

    if (!threadpool::SignalController::install())
    {
        refreshButton_->setEnabled(false);
        appendLog("Signal installation failed");
    }
    else
    {
        appendLog("SIGUSR1 and SIGINT handlers installed");
    }

    setRunning(false);
    timer_->start();

    appendLog("Thread-pool module ready");
}

ThreadPoolPanel::~ThreadPoolPanel()
{
    stopRequested_.store(true);

    if (pool_)
        pool_->stopAccepting();

    if (background_.joinable())
        background_.join();

    if (pool_)
        pool_->shutdown();
}

void ThreadPoolPanel::appendLog(
    const QString &message)
{
    log_->append(
        QDateTime::currentDateTime()
            .toString("HH:mm:ss")
        + " | " + message);
}

void ThreadPoolPanel::selectImages()
{
    const auto selected =
        QFileDialog::getOpenFileNames(
            this,
            "Select Input Images",
            QDir::homePath(),
            "Images (*.png *.jpg *.jpeg *.bmp)");

    if (selected.isEmpty())
        return;

    images_ = selected;

    imagesLabel_->setText(
        QString::number(images_.size())
        + " image(s) selected");

    appendLog("Input images selected");
}

void ThreadPoolPanel::selectOutputFolder()
{
    const QString folder =
        QFileDialog::getExistingDirectory(
            this,
            "Select Output Folder",
            QDir::homePath());

    if (folder.isEmpty())
        return;

    outputFolder_ = folder;
    folderLabel_->setText(folder);

    appendLog("Output folder selected");
}

void ThreadPoolPanel::setRunning(bool running)
{
    startButton_->setEnabled(!running);
    stopButton_->setEnabled(running);

    selectButton_->setEnabled(!running);
    folderButton_->setEnabled(!running);

    operationBox_->setEnabled(!running);
    modeBox_->setEnabled(!running);
    workersBox_->setEnabled(!running);
    parameterBox_->setEnabled(!running);
}

void ThreadPoolPanel::startProcessing()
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
        if (auto *panel = dynamic_cast<BatchPanel *>(widget))
            anotherModuleRunning |= panel->isRunning();
    }

    for (auto *widget : root->findChildren<QWidget *>())
    {
        if (auto *panel = dynamic_cast<IntegratedPanel *>(widget))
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
        QMessageBox::warning(
            this, "Missing Input",
            "Select images and an output folder first");

        return;
    }

    if (background_.joinable())
        background_.join();

    if (pool_)
        pool_->shutdown();

    pool_ = std::make_unique<threadpool::ThreadPool>(
        workersBox_->value(), 16);

    if (!pool_->start())
    {
        appendLog("Failed to start thread pool");
        pool_.reset();
        return;
    }

    std::vector<ipc::JobDescriptor> jobs;

    const QString batchId =
        QUuid::createUuid()
        .toString(QUuid::WithoutBraces);

    const auto operation =
        static_cast<ipc::ImageOperation>(
            operationBox_->currentIndex());

    const auto mode =
        modeBox_->currentIndex() == 0
        ? threadpool::SchedulingMode::Dynamic
        : threadpool::SchedulingMode::Static;

    for (int i = 0; i < images_.size(); ++i)
    {
        ipc::JobDescriptor job;

        job.jobId =
            batchId + "-" + QString::number(i + 1);

        job.inputPath = images_[i];

        job.outputPath =
            QDir(outputFolder_).filePath(
                QFileInfo(images_[i]).completeBaseName()
                + "_" + job.jobId + ".png");

        job.operation = operation;
        job.parameter = parameterBox_->value();
        job.submittedOrder = i + 1;

        jobs.push_back(job);
    }

    totalJobs_ = static_cast<int>(jobs.size());

    progress_->setValue(0);
    timeLabel_->setText("Processing...");
    throughputLabel_->setText("Calculating...");

    running_.store(true);
    finished_.store(false);
    stopRequested_.store(false);

    setRunning(true);

    statusLabel_->setText("Running");

    workerTable_->setRowCount(
        workersBox_->value());

    appendLog(
        QString("Starting %1 image jobs with %2 workers")
        .arg(totalJobs_)
        .arg(workersBox_->value()));

    const QString helper =
        QCoreApplication::applicationDirPath()
        + "/metadata_worker";

    background_ = std::thread(
        [this, jobs, mode, helper]()
    {
        auto metadata =
            threadpool::inspectImage(
                helper, jobs.front().inputPath);

        QString metadataMessage;

        if (metadata.success)
        {
            metadataMessage =
                QString("Metadata helper PID %1: %2 x %3")
                .arg(metadata.workerPid)
                .arg(metadata.metadata.value("width").toInt())
                .arg(metadata.metadata.value("height").toInt());
        }
        else
        {
            metadataMessage =
                "Metadata error: " + metadata.error;
        }

        QMetaObject::invokeMethod(
            this, [this, metadataMessage]()
        {
            appendLog(metadataMessage);
        }, Qt::QueuedConnection);

        auto report =
            threadpool::runImageJobs(
                *pool_, jobs, mode);

        pool_->shutdown();

        QMetaObject::invokeMethod(
            this, [this, report]()
        {
            timeLabel_->setText(
                QString::number(
                    report.totalSeconds, 'f', 3)
                + " seconds");

            double throughput =
                report.totalSeconds > 0
                ? report.succeeded / report.totalSeconds
                : 0.0;

            throughputLabel_->setText(
                QString::number(throughput, 'f', 2)
                + " images/sec");

            for (const auto &result : report.results)
            {
                if (result.ok)
                    appendLog("Saved: " + result.outputPath);
                else
                    appendLog("Not completed: "
                              + result.jobId + " "
                              + result.error);
            }

            appendLog(
                QString("Batch finished: %1 successful, "
                        "%2 failed")
                .arg(report.succeeded)
                .arg(report.failed));

            statusLabel_->setText(
                stopRequested_.load()
                ? "Stopped safely"
                : (report.accepted && report.failed == 0
                    ? "Completed"
                    : "Completed with errors"));

            running_.store(false);
            finished_.store(true);

            setRunning(false);
            refreshStatistics();

        }, Qt::QueuedConnection);
    });
}

void ThreadPoolPanel::stopProcessing()
{
    if (!running_.load() || !pool_)
        return;

    if (stopRequested_.exchange(true))
        return;

    pool_->stopAccepting();

    statusLabel_->setText("Stopping safely...");
    stopButton_->setEnabled(false);

    appendLog(
        "New tasks rejected; existing tasks draining");
}

void ThreadPoolPanel::refreshStatistics()
{
    if (!pool_)
        return;

    const auto completed = pool_->completedCount();
    const auto queued = pool_->queuedCount();

    completedLabel_->setText(
        QString::number(completed));

    queueLabel_->setText(
        QString::number(queued));

    if (totalJobs_ > 0)
    {
        progress_->setValue(
            static_cast<int>(
                completed * 100 / totalJobs_));
    }

    const auto counts =
        pool_->completedPerWorker();

    workerTable_->setRowCount(
        static_cast<int>(counts.size()));

    for (int i = 0;
         i < static_cast<int>(counts.size()); ++i)
    {
        workerTable_->setItem(i, 0,
            new QTableWidgetItem(
                QString("Worker %1").arg(i + 1)));

        workerTable_->setItem(i, 1,
            new QTableWidgetItem(
                QString::number(counts[i])));

        workerTable_->setItem(i, 2,
            new QTableWidgetItem(
                running_.load()
                ? "Pool running" : "Finished"));
    }
}

void ThreadPoolPanel::pollStatus()
{
    if (running_.load())
        refreshStatistics();

    if (threadpool::SignalController::takeRefreshRequest())
    {
        refreshStatistics();
        appendLog("SIGUSR1: statistics refreshed");
    }

    // SIGINT shutdown is coordinated by MainWindow.
}

} // namespace g9

