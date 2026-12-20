#include "process_panel.h"
#include "thread_pool_panel.h"
#include "integrated_panel.h"
#include <QMessageBox>

#include "batch_panel.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QTableWidget>
#include <QHeaderView>
#include <QTextEdit>
#include <QTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QUuid>
#include <QCoreApplication>
#include <QDateTime>
#include <QMessageBox>

namespace g9
{

BatchPanel::BatchPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);

    outer->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(this);

    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *page = new QWidget(scroll);

    page->setObjectName("modulePage");

    auto *layout = new QVBoxLayout(page);

    layout->setContentsMargins(24, 16, 24, 24);
    layout->setSpacing(12);

    auto *eyebrow = new QLabel(
        "MODULE 03 - BATCH ENGINE", page);

    eyebrow->setObjectName("eyebrow");

    auto *title = new QLabel(
        "Batch Pipeline", page);

    title->setObjectName("moduleTitle");

    auto *description = new QLabel(
        "Reusable memory buffers, First Fit and Best Fit "
        "allocation, parallel preparation and collection, "
        "and child-process output verification.", page);

    description->setObjectName("moduleDescription");
    description->setWordWrap(true);

    layout->addWidget(eyebrow);
    layout->addWidget(title);
    layout->addWidget(description);

    auto *configuration =
        new QGroupBox("Batch Configuration", page);

    auto *form = new QFormLayout(configuration);

    selectButton_ =
        new QPushButton("Select Images", configuration);

    imagesLabel_ =
        new QLabel("No images selected", configuration);

    auto *imageRow = new QHBoxLayout;

    imageRow->addWidget(selectButton_);
    imageRow->addWidget(imagesLabel_, 1);

    form->addRow("Input images:", imageRow);

    folderButton_ =
        new QPushButton("Select Output Folder", configuration);

    folderLabel_ =
        new QLabel("No folder selected", configuration);

    folderLabel_->setWordWrap(true);

    auto *folderRow = new QHBoxLayout;

    folderRow->addWidget(folderButton_);
    folderRow->addWidget(folderLabel_, 1);

    form->addRow("Output:", folderRow);

    operationBox_ = new QComboBox(configuration);

    operationBox_->addItems({
        "Grayscale",
        "Brightness",
        "Blur"
    });

    form->addRow("Image operation:", operationBox_);

    modeBox_ = new QComboBox(configuration);

    modeBox_->addItems({
        "First Fit",
        "Best Fit"
    });

    form->addRow("Allocation algorithm:", modeBox_);

    parameterBox_ = new QSpinBox(configuration);

    parameterBox_->setRange(0, 0);

    form->addRow("Operation parameter:", parameterBox_);

    timeoutBox_ = new QSpinBox(configuration);

    timeoutBox_->setRange(0, 600);
    timeoutBox_->setValue(30);
    timeoutBox_->setSuffix(" seconds");

    timeoutBox_->setSpecialValueText("Disabled");

    form->addRow("SIGALRM timeout:", timeoutBox_);

    layout->addWidget(configuration);

    auto *buttons = new QHBoxLayout;

    startButton_ = new QPushButton("Start Batch", page);

    stopButton_ = new QPushButton("Stop Batch", page);

    startButton_->setStyleSheet(
        "QPushButton { background: #087f78; "
        "color: white; padding: 10px; "
        "border-radius: 6px; font-weight: bold; }"
        "QPushButton:disabled { background: #94a3b8; }");

    stopButton_->setStyleSheet(
        "QPushButton { background: #c2410c; "
        "color: white; padding: 10px; "
        "border-radius: 6px; font-weight: bold; }"
        "QPushButton:disabled { background: #94a3b8; }");

    stopButton_->setEnabled(false);

    buttons->addWidget(startButton_);
    buttons->addWidget(stopButton_);

    layout->addLayout(buttons);

    auto *statusGroup =
        new QGroupBox("Live Batch Status", page);

    auto *statusLayout = new QVBoxLayout(statusGroup);

    statusLabel_ = new QLabel("Ready", statusGroup);

    statusLabel_->setStyleSheet(
        "font-size: 16px; font-weight: bold;");

    statisticsLabel_ = new QLabel(
        "Prepared: 0 | Completed: 0 | Failed: 0",
        statusGroup);

    statisticsLabel_->setWordWrap(true);

    progress_ = new QProgressBar(statusGroup);

    progress_->setRange(0, 100);
    progress_->setValue(0);

    timeLabel_ = new QLabel(
        "Batch time: 0 seconds", statusGroup);

    statusLayout->addWidget(statusLabel_);
    statusLayout->addWidget(statisticsLabel_);
    statusLayout->addWidget(progress_);
    statusLayout->addWidget(timeLabel_);

    layout->addWidget(statusGroup);

    auto *memoryGroup =
        new QGroupBox("Reusable Buffer Utilization", page);

    auto *memoryLayout = new QVBoxLayout(memoryGroup);

    memoryLabel_ = new QLabel(
        "Buffer pool: 20 MiB | Used buffers: 0 / 4",
        memoryGroup);

    memoryLabel_->setWordWrap(true);

    memoryProgress_ = new QProgressBar(memoryGroup);

    memoryProgress_->setRange(0, 100);
    memoryProgress_->setValue(0);

    memoryProgress_->setFormat(
        "Reserved capacity: %p%");

    memoryLayout->addWidget(memoryLabel_);
    memoryLayout->addWidget(memoryProgress_);

    layout->addWidget(memoryGroup);

    resultsTable_ = new QTableWidget(page);

    resultsTable_->setColumnCount(7);

    resultsTable_->setHorizontalHeaderLabels({
        "Job ID",
        "Result",
        "Requested KiB",
        "Allocated KiB",
        "Unused KiB",
        "Verifier PID",
        "SHA-256"
    });

    resultsTable_->horizontalHeader()->setSectionResizeMode(
        QHeaderView::ResizeToContents);

    resultsTable_->horizontalHeader()->setStretchLastSection(
        true);

    resultsTable_->setEditTriggers(
        QAbstractItemView::NoEditTriggers);

    resultsTable_->setMinimumHeight(200);

    layout->addWidget(
        new QLabel("Batch Results", page));

    layout->addWidget(resultsTable_);

    log_ = new QTextEdit(page);

    log_->setReadOnly(true);
    log_->setMinimumHeight(130);

    log_->document()->setMaximumBlockCount(500);

    layout->addWidget(
        new QLabel("Activity Log", page));

    layout->addWidget(log_);

    scroll->setWidget(page);

    outer->addWidget(scroll);

    connect(selectButton_, &QPushButton::clicked,
            this, &BatchPanel::selectImages);

    connect(folderButton_, &QPushButton::clicked,
            this, &BatchPanel::selectOutputFolder);

    connect(startButton_, &QPushButton::clicked,
            this, &BatchPanel::startProcessing);

    connect(stopButton_, &QPushButton::clicked,
            this, &BatchPanel::stopProcessing);

    connect(
        operationBox_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int index)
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
                parameterBox_->setValue(3);
            }
        });

    timer_ = new QTimer(this);

    connect(timer_, &QTimer::timeout,
            this, &BatchPanel::pollStatus);

    timer_->start(100);

    appendLog("Batch Pipeline initialized.");
    appendLog("First Fit and Best Fit available.");
    appendLog("Output verification uses fork, exec, pipe and FIFO.");
}

BatchPanel::~BatchPanel()
{
    timer_->stop();

    if (pipeline_)
        pipeline_->requestStop();

    if (background_.joinable())
        background_.join();
}

void BatchPanel::selectImages()
{
    auto selected = QFileDialog::getOpenFileNames(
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

void BatchPanel::selectOutputFolder()
{
    QString selected = QFileDialog::getExistingDirectory(
        this,
        "Select Output Folder",
        QDir::homePath());

    if (selected.isEmpty())
        return;

    outputFolder_ = selected;

    folderLabel_->setText(outputFolder_);

    appendLog("Output: " + outputFolder_);
}

void BatchPanel::setRunning(bool running)
{
    running_.store(running);

    selectButton_->setEnabled(!running);
    folderButton_->setEnabled(!running);
    operationBox_->setEnabled(!running);
    modeBox_->setEnabled(!running);
    parameterBox_->setEnabled(!running);
    timeoutBox_->setEnabled(!running);
    startButton_->setEnabled(!running);
    stopButton_->setEnabled(running);
}

void BatchPanel::startProcessing()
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
            this,
            "Missing Configuration",
            "Select input images and an output folder.");

        return;
    }

    if (background_.joinable())
        background_.join();

    pipeline_ = std::make_unique<batch::BatchPipeline>();

    report_ = batch::BatchReport{};

    finished_.store(false);

    totalJobs_ = images_.size();

    progress_->setValue(0);
    memoryProgress_->setValue(0);
    resultsTable_->setRowCount(0);

    std::vector<ipc::JobDescriptor> jobs;

    QString batchId = QUuid::createUuid().toString(
        QUuid::WithoutBraces);

    for (int i = 0; i < images_.size(); ++i)
    {
        ipc::JobDescriptor job;

        job.jobId = QString("batch_%1").arg(i + 1);

        job.inputPath = images_[i];

        QString name =
            QFileInfo(images_[i]).completeBaseName();

        job.outputPath = QDir(outputFolder_).filePath(
            QString("%1_%2_%3.png")
                .arg(name)
                .arg(batchId)
                .arg(i + 1));

        job.operation =
            static_cast<ipc::ImageOperation>(
                operationBox_->currentIndex());

        job.parameter = parameterBox_->value();

        job.submittedOrder = i + 1;

        jobs.push_back(job);
    }

    auto mode =
        modeBox_->currentIndex() == 0
        ? batch::AllocationMode::FirstFit
        : batch::AllocationMode::BestFit;

    unsigned int timeout = timeoutBox_->value();

    QString helper =
        QCoreApplication::applicationDirPath()
        + "/batch_worker";

    if (!QFileInfo(helper).isExecutable())
    {
        QMessageBox::warning(
            this,
            "Missing Worker",
            "Batch verification worker is not executable.");

        return;
    }

    setRunning(true);

    statusLabel_->setText("Running");

    appendLog(
        "Batch started using " + modeBox_->currentText());

    appendLog(
        QString("Jobs: %1 | Timeout: %2 seconds")
            .arg(totalJobs_)
            .arg(timeout));

    try
    {
        background_ = std::thread(
            [this, jobs, mode, helper, timeout]()
            {
                try
                {
                    report_ = pipeline_->runBatch(
                        jobs, mode, helper, timeout);
                }
                catch (const std::exception &error)
                {
                    report_.error =
                        QString::fromUtf8(error.what());
                }
                catch (...)
                {
                    report_.error = "Unexpected batch error.";
                }

                finished_.store(true);
            });
    }
    catch (const std::exception &error)
    {
        statusLabel_->setText("Start failed");

        appendLog(QString::fromUtf8(error.what()));

        setRunning(false);
    }
}

void BatchPanel::stopProcessing()
{
    if (!running_.load() || !pipeline_)
        return;

    pipeline_->requestStop();

    stopButton_->setEnabled(false);

    statusLabel_->setText("Stopping safely");

    appendLog(
        "Stop requested. Accepted jobs will finish safely.");
}

void BatchPanel::requestShutdown()
{
    stopProcessing();
}

void BatchPanel::pollStatus()
{
    if (!pipeline_ || !running_.load())
        return;

    bool done = finished_.load();

    if (done && background_.joinable())
        background_.join();

    auto snapshot = pipeline_->snapshot();

    auto memory = snapshot.memory;

    statisticsLabel_->setText(
        QString("Prepared: %1 / %2 | Completed: %3 | Failed: %4")
            .arg(snapshot.prepared)
            .arg(totalJobs_)
            .arg(snapshot.completed)
            .arg(snapshot.failed));

    progress_->setValue(
        totalJobs_ > 0
        ? static_cast<int>(
            snapshot.completed * 100 / totalJobs_)
        : 0);

    memoryLabel_->setText(
        QString(
            "Used buffers: %1 / %2 | Reserved: %3 MiB | "
            "Requested: %4 MiB | Unused: %5 MiB | Free: %6 MiB")
            .arg(memory.usedBuffers)
            .arg(memory.totalBuffers)
            .arg(memory.reservedCapacity / 1048576.0, 0, 'f', 2)
            .arg(memory.requestedBytes / 1048576.0, 0, 'f', 2)
            .arg(memory.unusedBytes / 1048576.0, 0, 'f', 2)
            .arg(memory.freeCapacity / 1048576.0, 0, 'f', 2));

    memoryProgress_->setValue(
        memory.totalCapacity > 0
        ? static_cast<int>(
            memory.reservedCapacity * 100
            / memory.totalCapacity)
        : 0);

    if (!done)
        return;

    resultsTable_->setRowCount(
        static_cast<int>(report_.results.size()));

    int row = 0;

    for (const auto &result : report_.results)
    {
        QString status =
            result.success ? "Verified" : "Failed";

        QStringList values = {
            result.jobId,
            status,
            QString::number(result.requestedBytes / 1024.0, 'f', 1),
            QString::number(result.allocatedBytes / 1024.0, 'f', 1),
            QString::number(result.unusedBytes / 1024.0, 'f', 1),
            QString::number(result.verificationPid),
            result.checksum
        };

        for (int column = 0; column < values.size(); ++column)
        {
            auto *item = new QTableWidgetItem(values[column]);

            if (column == 1 && !result.success)
                item->setToolTip(result.error);

            resultsTable_->setItem(row, column, item);
        }

        ++row;
    }

    timeLabel_->setText(
        QString(
            "Batch time: %1 s | Allocation time: %2 us | "
            "Cumulative unused memory: %3 MiB")
            .arg(report_.totalSeconds, 0, 'f', 3)
            .arg(report_.allocationMicroseconds, 0, 'f', 3)
            .arg(report_.totalUnusedBytes / 1048576.0, 0, 'f', 2));

    timeLabel_->setWordWrap(true);

    if (report_.timedOut)
        statusLabel_->setText("Timeout - SIGALRM");
    else if (report_.stopped)
        statusLabel_->setText("Stopped safely");
    else if (!report_.error.isEmpty())
        statusLabel_->setText("Batch error");
    else if (report_.failed > 0)
        statusLabel_->setText("Completed with failures");
    else
        statusLabel_->setText("Completed");

    appendLog(
        QString("Successful: %1 | Failed: %2 | Verified: %3")
            .arg(report_.succeeded)
            .arg(report_.failed)
            .arg(report_.verifiedImages));

    appendLog(
        QString("Peak used buffers: %1")
            .arg(report_.peakUsedBuffers));

    appendLog(
        QString("Cumulative unused memory: %1 MiB")
            .arg(report_.totalUnusedBytes / 1048576.0, 0, 'f', 2));

    if (!report_.error.isEmpty())
        appendLog(report_.error);

    appendLog(
        QString("Buffers still in use: %1")
            .arg(memory.usedBuffers));

    setRunning(false);
}

void BatchPanel::appendLog(const QString &message)
{
    log_->append(
        "[" + QDateTime::currentDateTime()
            .toString("HH:mm:ss") + "] "
        + message.toHtmlEscaped());
}

} // namespace g9
