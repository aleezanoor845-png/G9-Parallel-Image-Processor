#pragma once

#include <QWidget>
#include <QStringList>

#include <memory>
#include <thread>
#include <atomic>

#include "modules/batch/batch_pipeline.h"

class QPushButton;
class QLabel;
class QComboBox;
class QSpinBox;
class QProgressBar;
class QTableWidget;
class QTextEdit;
class QTimer;

namespace g9
{

class BatchPanel : public QWidget
{
public:
    explicit BatchPanel(QWidget *parent = nullptr);

    ~BatchPanel() override;

    bool isRunning() const
    {
        return running_.load();
    }

    void requestShutdown();

private:
    void selectImages();
    void selectOutputFolder();
    void startProcessing();
    void stopProcessing();
    void pollStatus();
    void setRunning(bool running);
    void appendLog(const QString &message);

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
    QLabel *memoryLabel_;
    QLabel *timeLabel_;

    QComboBox *operationBox_;
    QComboBox *modeBox_;

    QSpinBox *parameterBox_;
    QSpinBox *timeoutBox_;

    QProgressBar *progress_;
    QProgressBar *memoryProgress_;

    QTableWidget *resultsTable_;
    QTextEdit *log_;
    QTimer *timer_;

    std::unique_ptr<batch::BatchPipeline> pipeline_;

    std::thread background_;

    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};

    batch::BatchReport report_;

    int totalJobs_ = 0;
};

} // namespace g9
