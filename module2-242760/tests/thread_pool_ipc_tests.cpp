#include <QCoreApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QString>

#include <cstdio>

#include "modules/thread_pool/metadata_runner.h"

using namespace g9::threadpool;

int failures = 0;

void check(bool condition, const char *message)
{
    std::printf("[%s] %s\n",
                condition ? "PASS" : "FAIL",
                message);

    if (!condition)
        ++failures;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    std::puts("THREAD POOL IPC TESTS");
    std::puts("---------------------");

    QString helper =
        QCoreApplication::applicationDirPath()
        + "/metadata_worker";

    QTemporaryDir tempDir;

    if (!tempDir.isValid())
        return 1;

    QString imagePath =
        tempDir.path() + "/sample.png";

    QImage image(320, 240, QImage::Format_RGB32);
    image.fill(qRgb(100, 150, 200));

    if (!image.save(imagePath))
        return 1;

    MetadataResult result =
        inspectImage(helper, imagePath);

    check(result.started, "Child process created");
    check(result.workerPid > 0, "Valid child PID");
    check(result.reaped, "Child process reaped");
    check(result.exitCode == 0, "Helper exited successfully");
    check(result.success, "Metadata received through FIFO");

    check(result.metadata.value("width").toInt() == 320,
          "Correct image width");

    check(result.metadata.value("height").toInt() == 240,
          "Correct image height");

    check(result.metadata.value("file_size").toDouble() > 0,
          "Valid image file size");

    std::printf("Worker PID: %lld\n",
                static_cast<long long>(result.workerPid));

    std::printf("Image dimensions: %d x %d\n",
                result.metadata.value("width").toInt(),
                result.metadata.value("height").toInt());

    MetadataResult missing =
        inspectImage(helper,
                     tempDir.path() + "/missing.png");

    check(missing.started,
          "Missing-image helper started");

    check(missing.reaped,
          "Failed child process reaped");

    check(!missing.success && !missing.error.isEmpty(),
          "Missing image error handled");

    MetadataResult invalid =
        inspectImage("/nonexistent/helper", imagePath);

    check(!invalid.started && !invalid.success,
          "Invalid helper path handled");

    if (failures == 0)
    {
        std::puts("ALL THREAD POOL IPC TESTS PASSED");
        return 0;
    }

    std::printf("%d CHECK(S) FAILED\n", failures);

    return 1;
}
