#pragma once

#include <QWidget>
#include <QStringList>

#include <memory>
#include <thread>
#include <atomic>

#include "modules/process/process_scheduler.h"

class QPushButton;
class QLabel;
class QComboBox;
class QSpinBox;
class QProgressBar;
class QTextEdit;
class QTableWidget;
class QTimer;

namespace g9
{

class ProcessPanel : public QWidget
{
public:
    explicit ProcessPanel(QWidget *parent = nullptr);
    ~ProcessPanel() override;

    bool isRunning() const
    {
        return running_.load();
    }

    void requestShutdown()
    {
        stopProcessing();
    }


private:
    void selectImages();
    void selectOutputFolder();
    void startProcessing();
    void stopProcessing();
    void pollStatus();
    void appendLog(const QString &message);
    void setRunning(bool running);

    QStringList images_;
    QString outputFolder_;

    QPushButton *selectButton_;
    QPushButton *folderButton_;
    QPushButton *startButton_;
    QPushButton *stopButton_;

    QLabel *imagesLabel_;
    QLabel *folderLabel_;
    QLabel *statusLabel_;
    QLabel *statisticsLabel_;
    QLabel *timeLabel_;

    QComboBox *operationBox_;
    QComboBox *modeBox_;

    QSpinBox *workersBox_;
    QSpinBox *parameterBox_;

    QProgressBar *progress_;
    QTableWidget *processTable_;
    QTextEdit *log_;
    QTimer *timer_;

    std::unique_ptr<process::ProcessScheduler> scheduler_;

    std::thread background_;

    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};
    std::atomic<bool> stopRequested_{false};

    process::ProcessBatchReport report_;

    int totalJobs_ = 0;
};

} // namespace g9
