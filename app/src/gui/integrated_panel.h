#pragma once

#include <QWidget>
#include <QStringList>
#include <atomic>
#include <memory>
#include <thread>

#include "modules/integration/integrated_pipeline.h"

class QPushButton;
class QLabel;
class QProgressBar;
class QTextEdit;
class QTimer;

namespace g9
{

class IntegratedPanel final : public QWidget
{
public:
    explicit IntegratedPanel(QWidget *parent = nullptr);
    ~IntegratedPanel() override;

    bool isRunning() const
    {
        return running_.load();
    }

    void requestShutdown();

private:
    void selectImages();
    void selectOutput();
    void startProcessing();
    void stopProcessing();
    void pauseProcessing();
    void resumeProcessing();
    void updateGroupStatus();
    void pollStatus();
    void appendLog(const QString &message);

    QStringList images_;
    QString outputFolder_;

    QPushButton *selectButton_;
    QPushButton *outputButton_;
    QPushButton *startButton_;
    QPushButton *stopButton_;
    QPushButton *pauseButton_;
    QPushButton *resumeButton_;

    QLabel *inputLabel_;
    QLabel *outputLabel_;
    QLabel *statusLabel_;
    QLabel *pgidLabel_;
    QLabel *groupStateLabel_;
    QLabel *activeWorkersLabel_;
    QLabel *processLabel_;
    QLabel *threadLabel_;
    QLabel *batchLabel_;
    QLabel *summaryLabel_;
    QLabel *timeLabel_;

    QProgressBar *progress_;
    QTextEdit *log_;
    QTimer *timer_;

    std::unique_ptr<integration::IntegratedPipeline> pipeline_;

    std::thread background_;

    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};

    integration::IntegratedReport report_;

    int processCount_ = 0;
    int threadCount_ = 0;
};

} // namespace g9
