#include "common/ipc_protocol.h"
#include "modules/process/process_job_runner.h"

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

#include <cerrno>
#include <iostream>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{

int failures = 0;

void expect(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

QString workerPath()
{
    return QCoreApplication::applicationDirPath()
        + QStringLiteral("/image_worker");
}

QString fifoPath(const QTemporaryDir &directory)
{
    return directory.filePath(QStringLiteral("process-events.fifo"));
}

bool createFifo(const QString &path)
{
    const QByteArray localPath = path.toLocal8Bit();
    return mkfifo(localPath.constData(), 0600) == 0;
}

g9::ipc::JobDescriptor grayscaleJob(const QString &inputPath,
                                    const QString &outputPath)
{
    return {
        QStringLiteral("process-test-job"),
        inputPath,
        outputPath,
        g9::ipc::ImageOperation::Grayscale,
        0,
        1
    };
}

void expectReaped(const g9::process::ExecutionResult &result)
{
    if (!result.started || result.workerPid <= 0)
    {
        expect(false, "worker was started before checking reaping");
        return;
    }

    int status = 0;
    errno = 0;
    const pid_t waitResult = waitpid(
        static_cast<pid_t>(result.workerPid), &status, WNOHANG);

    expect(waitResult == -1 && errno == ECHILD,
           "runner reaped the child and left no waitable process");
}

void testSuccessfulJobReportsFifoEvents()
{
    QTemporaryDir directory;
    expect(directory.isValid(), "temporary directory is available");
    if (!directory.isValid())
        return;

    const QString inputPath = directory.filePath(QStringLiteral("input.png"));
    const QString outputPath = directory.filePath(QStringLiteral("output.png"));
    const QString eventsPath = fifoPath(directory);

    QImage input(2, 1, QImage::Format_RGBA8888);
    input.setPixelColor(0, 0, QColor(255, 0, 0, 255));
    input.setPixelColor(1, 0, QColor(0, 255, 0, 255));
    expect(input.save(inputPath, "PNG"), "test image is saved");
    expect(createFifo(eventsPath), "process event FIFO is created");

    g9::process::ProcessJobRunner runner(workerPath(), eventsPath);
    const auto result = runner.run(grayscaleJob(inputPath, outputPath));

    expect(result.started, "runner forked a worker");
    expect(result.reaped, "runner waited for its worker");
    expect(result.succeeded(), "worker completed the image job");
    expect(result.elapsedMs >= 0, "runner recorded elapsed time");
    expectReaped(result);

    int progressEvents = 0;
    bool receivedSuccess = false;
    for (const auto &event : result.events)
    {
        if (event.type == g9::ipc::MessageType::JobProgress)
            ++progressEvents;

        if (event.type == g9::ipc::MessageType::JobResult
            && event.payload.value(QStringLiteral("success")).toBool())
        {
            receivedSuccess = true;
            const QJsonObject image =
                event.payload.value(QStringLiteral("image")).toObject();
            expect(image.value(QStringLiteral("width")).toInt() == 2,
                   "FIFO result reports image width");
            expect(image.value(QStringLiteral("height")).toInt() == 1,
                   "FIFO result reports image height");
            expect(image.value(QStringLiteral("path")).toString() == outputPath,
                   "FIFO result reports output path");
        }
    }

    expect(progressEvents >= 3, "FIFO reports multiple progress updates");
    expect(receivedSuccess, "FIFO reports successful result metadata");

    QImage output(outputPath);
    expect(!output.isNull(), "worker created the output image");
    if (!output.isNull())
    {
        expect(output.size() == input.size(),
               "worker output has the input dimensions");
        const QColor pixel = output.pixelColor(0, 0);
        expect(pixel.red() == 76
                   && pixel.green() == 76
                   && pixel.blue() == 76,
               "worker applied grayscale to the output");
    }

    QFile::remove(eventsPath);
}

void testWorkerFailureIsReportedAndReaped()
{
    QTemporaryDir directory;
    if (!directory.isValid())
    {
        expect(false, "temporary directory is available for failure test");
        return;
    }

    const QString eventsPath = fifoPath(directory);
    expect(createFifo(eventsPath), "failure-test FIFO is created");

    const QString missingInput =
        directory.filePath(QStringLiteral("missing.png"));
    const QString output =
        directory.filePath(QStringLiteral("unused-output.png"));

    g9::process::ProcessJobRunner runner(workerPath(), eventsPath);
    const auto result = runner.run(grayscaleJob(missingInput, output));

    expect(result.started, "worker starts for a missing-input job");
    expect(result.reaped, "failed worker is still reaped");
    expect(!result.succeeded(), "missing input is reported as a failed job");
    expect(result.exitCode == 3, "worker returns the input-processing error code");
    expectReaped(result);

    bool receivedFailure = false;
    for (const auto &event : result.events)
    {
        if (event.type == g9::ipc::MessageType::JobResult
            && !event.payload.value(QStringLiteral("success")).toBool())
        {
            receivedFailure =
                !event.payload.value(QStringLiteral("error")).toString().isEmpty();
        }
    }

    expect(receivedFailure, "FIFO reports the failed job and its error");
    QFile::remove(eventsPath);
}

void testExecFailureIsReaped()
{
    QTemporaryDir directory;
    if (!directory.isValid())
    {
        expect(false, "temporary directory is available for exec failure test");
        return;
    }

    const QString eventsPath = fifoPath(directory);
    expect(createFifo(eventsPath), "exec-failure FIFO is created");

    const QString inputPath = directory.filePath(QStringLiteral("input.png"));
    const QString outputPath = directory.filePath(QStringLiteral("output.png"));
    QImage input(1, 1, QImage::Format_RGBA8888);
    input.fill(QColor(10, 20, 30, 255));
    expect(input.save(inputPath, "PNG"), "exec-failure fixture is saved");

    g9::process::ProcessJobRunner runner(
        directory.filePath(QStringLiteral("missing-worker")), eventsPath);
    const auto result = runner.run(grayscaleJob(inputPath, outputPath));

    expect(result.started, "fork succeeds before the missing executable is checked");
    expect(result.reaped, "exec failure child is reaped");
    expect(!result.succeeded(), "missing worker executable is reported");
    expect(result.exitCode == 127, "failed exec uses exit code 127");
    expectReaped(result);
    QFile::remove(eventsPath);
}

void testOutputIsNotOverwritten()
{
    QTemporaryDir directory;
    if (!directory.isValid())
    {
        expect(false, "temporary directory is available for overwrite test");
        return;
    }

    const QString eventsPath = fifoPath(directory);
    expect(createFifo(eventsPath), "overwrite-test FIFO is created");

    const QString inputPath = directory.filePath(QStringLiteral("input.png"));
    const QString outputPath = directory.filePath(QStringLiteral("output.png"));

    QImage input(1, 1, QImage::Format_RGBA8888);
    input.fill(QColor(200, 10, 20, 255));
    expect(input.save(inputPath, "PNG"), "overwrite-test input is saved");

    QImage existing(1, 1, QImage::Format_RGBA8888);
    existing.fill(QColor(1, 2, 3, 255));
    expect(existing.save(outputPath, "PNG"), "existing output is prepared");

    g9::process::ProcessJobRunner runner(workerPath(), eventsPath);
    const auto result = runner.run(grayscaleJob(inputPath, outputPath));

    expect(result.started && result.reaped,
           "overwrite-test worker starts and is reaped");
    expect(!result.succeeded(),
           "worker reports an existing output as a failure");
    expectReaped(result);

    bool receivedFailure = false;
    for (const auto &event : result.events)
    {
        if (event.type == g9::ipc::MessageType::JobResult
            && !event.payload.value(QStringLiteral("success")).toBool())
        {
            receivedFailure = true;
        }
    }
    expect(receivedFailure, "FIFO reports output-save failure");

    const QImage after(outputPath);
    expect(after.pixelColor(0, 0) == QColor(1, 2, 3, 255),
           "existing output image remains unchanged");
    QFile::remove(eventsPath);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);

    testSuccessfulJobReportsFifoEvents();
    testWorkerFailureIsReportedAndReaped();
    testExecFailureIsReaped();
    testOutputIsNotOverwritten();

    if (failures != 0)
    {
        std::cerr << failures << " process-engine test(s) failed.\n";
        return 1;
    }

    std::cout << "All process-engine tests passed.\n";
    return 0;
}
