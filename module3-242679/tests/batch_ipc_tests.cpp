#include "modules/batch/batch_ipc_runner.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>
#include <QDir>

#include <sys/wait.h>
#include <cerrno>
#include <iostream>
#include <cstdlib>

using namespace g9::batch;

void require(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QTemporaryDir directory;

    require(directory.isValid(),
            "Temporary directory failed");

    QString helper =
        QCoreApplication::applicationDirPath()
        + "/batch_worker";

    QString path =
        directory.filePath("output.png");

    QImage image(
        320, 240,
        QImage::Format_RGBA8888);

    image.fill(QColor(140, 140, 140));

    require(image.save(path),
            "Image creation failed");

    auto result = verifyOutput(helper, path);

    if (!result.success)
    {
        std::cerr << result.error.toStdString()
                  << '\n';
    }

    require(result.started,
            "Child process did not start");

    require(result.workerPid > 0,
            "Invalid child PID");

    require(result.reaped,
            "Child process not reaped");

    require(result.exitCode == 0,
            "Unexpected child exit code");

    require(result.success,
            "Image verification failed");

    require(
        result.verification.value("width").toInt()
        == 320,
        "Incorrect image width");

    require(
        result.verification.value("height").toInt()
        == 240,
        "Incorrect image height");

    require(
        result.verification.value("pixel_count").toInt()
        == 76800,
        "Incorrect pixel count");

    require(
        result.verification.value("decoded_bytes").toInt()
        == 307200,
        "Incorrect decoded memory size");

    require(
        result.verification.value("checksum")
            .toString().size() == 64,
        "Invalid SHA256 checksum");

    require(
        result.verification.value("worker_type")
            .toString() == "batch_verification",
        "Incorrect worker type");

    std::cout << "PASS: Fork and exec\n";

    std::cout << "Child PID: "
              << result.workerPid << '\n';

    std::cout << "PASS: Unnamed pipe request\n";

    std::cout << "PASS: Named FIFO response\n";

    std::cout << "Verified image: 320 x 240\n";

    std::cout << "Pixel count: 76800\n";

    std::cout << "Decoded bytes: 307200\n";

    std::cout << "SHA256: "
              << result.verification.value("checksum")
                    .toString().toStdString()
              << '\n';

    int status = 0;

    errno = 0;

    require(
        waitpid(
            static_cast<pid_t>(result.workerPid),
            &status, WNOHANG) == -1 &&
        errno == ECHILD,
        "Child was not fully reaped");

    std::cout << "PASS: Child process reaped\n";

    auto missing = verifyOutput(
        helper,
        directory.filePath("missing.png"));

    require(!missing.success,
            "Missing image accepted");

    require(missing.started && missing.reaped,
            "Failed child not reaped");

    std::cout << "PASS: Missing image handled\n";

    auto unavailable = verifyOutput(
        directory.filePath("missing_worker"),
        path);

    require(!unavailable.success &&
            !unavailable.started,
            "Invalid helper accepted");

    std::cout << "PASS: Missing helper handled\n";

    std::cout << "ALL BATCH IPC TESTS PASSED\n";

    return 0;
}
