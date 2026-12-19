#pragma once

#include <QWidget>
#include <QStringList>

#include <memory>
#include <thread>
#include <atomic>

#include "modules/thread_pool/thread_pool.h"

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

class ThreadPoolPanel : public QWidget
{
public:
    explicit ThreadPoolPanel(QWidget *parent = nullptr);
    ~ThreadPoolPanel() override;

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
    void refreshStatistics();
    void pollStatus();
    void appendLog(const QString &message);
    void setRunning(bool running);

    QStringList images_;
    QString outputFolder_;

    QPushButton *selectButton_;
    QPushButton *folderButton_;
    QPushButton *startButton_;
    QPushButton *stopButton_;
    QPushButton *refreshButton_;

    QLabel *imagesLabel_;
    QLabel *folderLabel_;
    QLabel *statusLabel_;
    QLabel *queueLabel_;
    QLabel *completedLabel_;
    QLabel *timeLabel_;
    QLabel *throughputLabel_;

    QComboBox *operationBox_;
    QComboBox *modeBox_;

    QSpinBox *workersBox_;
    QSpinBox *parameterBox_;

    QProgressBar *progress_;
    QTableWidget *workerTable_;
    QTextEdit *log_;

    QTimer *timer_;

    std::unique_ptr<threadpool::ThreadPool> pool_;
    std::thread background_;

    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};
    std::atomic<bool> stopRequested_{false};

    int totalJobs_ = 0;
};

} // namespace g9
