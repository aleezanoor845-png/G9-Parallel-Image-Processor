#include "thread_pool_panel.h"
#include "batch_panel.h"
#include "integrated_panel.h"
#include <QMessageBox>

#include "process_panel.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QTextEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QUuid>
#include <QDateTime>
#include <QAbstractItemView>

namespace g9
{

ProcessPanel::ProcessPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);

    layout->setContentsMargins(20, 12, 20, 20);
    layout->setSpacing(12);

    auto *title = new QLabel("MODULE 01 - PROCESS ENGINE");
    title->setObjectName("eyebrow");

    auto *heading = new QLabel("Process-Based Image Engine");
    heading->setObjectName("moduleTitle");

    auto *description = new QLabel(
        "Concurrent child processes using fork, exec, "
        "pipes, FIFO and FCFS / SJF scheduling.");

    description->setWordWrap(true);

    layout->addWidget(title);
    layout->addWidget(heading);
    layout->addWidget(description);

    auto *settings = new QGroupBox("Processing Configuration");
    auto *form = new QFormLayout(settings);

    selectButton_ = new QPushButton("Select Images");
    folderButton_ = new QPushButton("Choose Output Folder");

    imagesLabel_ = new QLabel("No images selected");
    folderLabel_ = new QLabel("No folder selected");
    folderLabel_->setWordWrap(true);

    auto *imageRow = new QHBoxLayout;
    imageRow->addWidget(selectButton_);
    imageRow->addWidget(imagesLabel_, 1);

    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(folderButton_);
    folderRow->addWidget(folderLabel_, 1);

    form->addRow("Input images:", imageRow);
    form->addRow("Output:", folderRow);

    operationBox_ = new QComboBox;
    operationBox_->addItems({
        "Grayscale",
        "Brightness",
        "Blur"
    });

    modeBox_ = new QComboBox;
    modeBox_->addItems({
        "FCFS - First Come First Served",
        "SJF - Shortest Job First"
    });

    workersBox_ = new QSpinBox;
    workersBox_->setRange(1, 16);
    workersBox_->setValue(3);

    parameterBox_ = new QSpinBox;
    parameterBox_->setRange(0, 0);

    form->addRow("Image operation:", operationBox_);
    form->addRow("Scheduling algorithm:", modeBox_);
    form->addRow("Maximum workers:", workersBox_);
    form->addRow("Operation parameter:", parameterBox_);

    layout->addWidget(settings);

    startButton_ = new QPushButton("Start Processing");
    stopButton_ = new QPushButton("Stop Processing");

    startButton_->setStyleSheet(
        "background:#087f78;color:white;"
        "padding:9px;font-weight:bold;border-radius:6px;");

    stopButton_->setStyleSheet(
        "background:#b45309;color:white;"
        "padding:9px;border-radius:6px;");

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(startButton_);
    buttons->addWidget(stopButton_);

    layout->addLayout(buttons);

    auto *statistics = new QGroupBox("Live Process Statistics");
    auto *statsLayout = new QVBoxLayout(statistics);

    statusLabel_ = new QLabel("Status: Ready");
    statisticsLabel_ = new QLabel(
        "Queued: 0 | Active: 0 | Completed: 0 | Failed: 0");

    statisticsLabel_->setWordWrap(true);

    timeLabel_ = new QLabel("Execution time: 0.000 seconds");

    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setValue(0);

    statsLayout->addWidget(statusLabel_);
    statsLayout->addWidget(statisticsLabel_);
    statsLayout->addWidget(timeLabel_);
    statsLayout->addWidget(progress_);

    layout->addWidget(statistics);

    processTable_ = new QTableWidget(0, 5);

    processTable_->setHorizontalHeaderLabels({
        "Job ID",
        "PID",
        "State",
        "Time (ms)",
        "Result"
    });

    processTable_->horizontalHeader()->setSectionResizeMode(
        QHeaderView::Stretch);

    processTable_->setEditTriggers(
        QAbstractItemView::NoEditTriggers);

    processTable_->setMinimumHeight(230);

    layout->addWidget(processTable_);

    layout->addWidget(new QLabel("Activity Log"));

    log_ = new QTextEdit;
    log_->setReadOnly(true);
    log_->setMinimumHeight(130);

    layout->addWidget(log_);

    scroll->setWidget(page);
    outer->addWidget(scroll);

    connect(selectButton_, &QPushButton::clicked,
            this, &ProcessPanel::selectImages);

    connect(folderButton_, &QPushButton::clicked,
            this, &ProcessPanel::selectOutputFolder);

    connect(startButton_, &QPushButton::clicked,
            this, &ProcessPanel::startProcessing);

    connect(stopButton_, &QPushButton::clicked,
            this, &ProcessPanel::stopProcessing);

    connect(operationBox_,
            &QComboBox::currentIndexChanged,
            this,
            [this](int index)
    {
        if (index == 1)
        {
            parameterBox_->setRange(-255, 255);
            parameterBox_->setValue(40);
        }
        else if (index == 2)
        {
            parameterBox_->setRange(1, 10);
            parameterBox_->setValue(2);
        }
        else
        {
            parameterBox_->setRange(0, 0);
        }
    });

    timer_ = new QTimer(this);

    connect(timer_, &QTimer::timeout,
            this, &ProcessPanel::pollStatus);

    timer_->start(100);

    if (process::ProcessSignals::install(false))
        appendLog("SIGCHLD handler installed.");
    else
        appendLog("ERROR: Could not install SIGCHLD handler.");

    appendLog("Process Engine ready.");

    setRunning(false);
}

ProcessPanel::~ProcessPanel()
{
    timer_->stop();

    if (scheduler_)
        scheduler_->requestStop();

    if (background_.joinable())
        background_.join();
}

void ProcessPanel::appendLog(const QString &message)
{
    log_->append(
        QDateTime::currentDateTime().toString("hh:mm:ss")
        + " | " + message.toHtmlEscaped());
}

void ProcessPanel::selectImages()
{
    QStringList selected = QFileDialog::getOpenFileNames(
        this,
        "Select Input Images",
        QDir::homePath(),
        "Images (*.png *.jpg *.jpeg *.bmp)");

    if (selected.isEmpty())
        return;

    images_ = selected;

    imagesLabel_->setText(
        QString("%1 images selected").arg(images_.size()));

    appendLog(imagesLabel_->text());
}

void ProcessPanel::selectOutputFolder()
{
    QString selected = QFileDialog::getExistingDirectory(
        this,
        "Select Output Directory",
        QDir::homePath());

    if (selected.isEmpty())
        return;

    outputFolder_ = selected;
    folderLabel_->setText(outputFolder_);

    appendLog("Output folder selected.");
}

void ProcessPanel::setRunning(bool running)
{
    running_.store(running);

    selectButton_->setEnabled(!running);
    folderButton_->setEnabled(!running);
    operationBox_->setEnabled(!running);
    modeBox_->setEnabled(!running);
    workersBox_->setEnabled(!running);
    parameterBox_->setEnabled(!running);

    startButton_->setEnabled(!running);
    stopButton_->setEnabled(running);
}

void ProcessPanel::startProcessing()
{
    if (running_.load())
        return;

    // Reject another module start while a batch is active.
    auto *root = window();

    bool anotherModuleRunning = false;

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
        appendLog("Select images and output folder first.");
        return;
    }

    if (background_.joinable())
        background_.join();

    QString workerPath =
        QCoreApplication::applicationDirPath()
        + "/image_worker";

    if (!QFileInfo(workerPath).isExecutable())
    {
        appendLog("ERROR: image_worker executable not found.");
        return;
    }

    scheduler_ = std::make_unique<process::ProcessScheduler>(
        workerPath,
        workersBox_->value());

    std::vector<ipc::JobDescriptor> jobs;

    QString batchId =
        QUuid::createUuid().toString(QUuid::WithoutBraces);

    for (int i = 0; i < images_.size(); ++i)
    {
        ipc::JobDescriptor job;

        job.jobId = QString("Job_%1").arg(i + 1);
        job.inputPath = images_[i];

        job.outputPath = QDir(outputFolder_).filePath(
            QFileInfo(images_[i]).completeBaseName()
            + "_" + batchId
            + QString("_%1.png").arg(i + 1));

        job.operation =
            static_cast<ipc::ImageOperation>(
                operationBox_->currentIndex());

        job.parameter = parameterBox_->value();
        job.submittedOrder = i + 1;

        jobs.push_back(job);
    }

    const auto mode =
        modeBox_->currentIndex() == 0
        ? process::SchedulingMode::FCFS
        : process::SchedulingMode::SJF;

    totalJobs_ = images_.size();

    report_ = {};
    finished_.store(false);
    stopRequested_.store(false);

    processTable_->setRowCount(0);
    progress_->setValue(0);

    statusLabel_->setText("Status: Processing");
    timeLabel_->setText("Execution time: Running");

    setRunning(true);

    appendLog(
        "Starting " + QString::number(totalJobs_)
        + " jobs using " + modeBox_->currentText());

    background_ = std::thread(
        [this, jobs = std::move(jobs), mode]()
    {
        report_ = scheduler_->runBatch(jobs, mode);
        finished_.store(true);
    });
}

void ProcessPanel::stopProcessing()
{
    if (!running_.load() || !scheduler_)
        return;

    stopRequested_.store(true);
    scheduler_->requestStop();

    stopButton_->setEnabled(false);

    statusLabel_->setText("Status: Stopping");

    appendLog(
        "Stop requested. Active workers will finish safely.");
}

void ProcessPanel::pollStatus()
{
    if (!scheduler_ || !running_.load())
        return;

    const auto snapshot = scheduler_->snapshot();

    statisticsLabel_->setText(
        QString(
            "Queued: %1 | Active: %2 | Completed: %3 | "
            "Failed: %4 | SIGCHLD: %5")
        .arg(static_cast<qulonglong>(snapshot.queued))
        .arg(static_cast<qulonglong>(snapshot.active))
        .arg(static_cast<qulonglong>(snapshot.completed))
        .arg(static_cast<qulonglong>(snapshot.failed))
        .arg(static_cast<qulonglong>(
            snapshot.childNotifications)));

    if (totalJobs_ > 0)
    {
        progress_->setValue(
            static_cast<int>(
                snapshot.completed * 100 / totalJobs_));
    }

    const auto active = scheduler_->activeResults();
    const auto completed = scheduler_->completedResults();

    processTable_->setRowCount(0);

    auto addRow = [this](
        const process::ProcessJobResult &result,
        bool running)
    {
        int row = processTable_->rowCount();

        processTable_->insertRow(row);

        const auto &execution = result.execution;

        QString state = running
            ? "Running"
            : (execution.reaped ? "Reaped" : "Finished");

        QString outcome = running
            ? "Processing"
            : (execution.succeeded() ? "Success" : "Failed");

        processTable_->setItem(
            row, 0, new QTableWidgetItem(result.jobId));

        processTable_->setItem(
            row, 1, new QTableWidgetItem(
                QString::number(execution.workerPid)));

        processTable_->setItem(
            row, 2, new QTableWidgetItem(state));

        processTable_->setItem(
            row, 3, new QTableWidgetItem(
                running ? "-" :
                QString::number(execution.elapsedMs)));

        processTable_->setItem(
            row, 4, new QTableWidgetItem(outcome));
    };

    for (const auto &result : active)
        addRow(result, true);

    for (const auto &result : completed)
        addRow(result, false);

    if (finished_.load())
    {
        if (background_.joinable())
            background_.join();

        timeLabel_->setText(
            QString(
                "Batch time: %1 s | Total completion time: %2 s")
            .arg(report_.totalSeconds, 0, 'f', 3)
            .arg(report_.totalCompletionSeconds, 0, 'f', 3));

        if (stopRequested_.load())
            statusLabel_->setText("Status: Stopped");
        else if (!report_.error.isEmpty() || report_.failed)
            statusLabel_->setText("Status: Completed with errors");
        else
            statusLabel_->setText("Status: Completed");

        appendLog(
            QString("Successful: %1 | Failed: %2")
            .arg(static_cast<qulonglong>(report_.succeeded))
            .arg(static_cast<qulonglong>(report_.failed)));

        appendLog(
            QString("Peak concurrent workers: %1")
            .arg(static_cast<qulonglong>(
                report_.peakActiveWorkers)));

        if (!report_.error.isEmpty())
            appendLog(report_.error);

        setRunning(false);
    }
}

} // namespace g9
