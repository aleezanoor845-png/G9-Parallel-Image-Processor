#include <QCoreApplication>
#include <QImage>
#include <QImageReader>
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QByteArrayView>

#include <iostream>
#include <string>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    std::string input;

    if (!std::getline(std::cin, input))
    {
        std::cerr << "No output image path received\n";
        return 1;
    }

    const QString path =
        QString::fromStdString(input);

    QJsonObject result;

    result["input_path"] = path;

    result["worker_pid"] =
        QCoreApplication::applicationPid();

    result["worker_type"] =
        "batch_verification";

    QImageReader reader(path);

    QImage image = reader.read();

    if (image.isNull())
    {
        result["success"] = false;
        result["error"] = reader.errorString();

        std::cout << QJsonDocument(result)
            .toJson(QJsonDocument::Compact)
            .constData() << std::endl;

        return 2;
    }

    image = image.convertToFormat(
        QImage::Format_RGBA8888);

    if (image.isNull())
    {
        result["success"] = false;
        result["error"] = "Image conversion failed";

        std::cout << QJsonDocument(result)
            .toJson(QJsonDocument::Compact)
            .constData() << std::endl;

        return 3;
    }

    QCryptographicHash hash(
        QCryptographicHash::Sha256);

    for (int y = 0; y < image.height(); ++y)
    {
        hash.addData(QByteArrayView(
            reinterpret_cast<const char *>(
                image.constScanLine(y)),
            image.width() * 4));
    }

    result["success"] = true;

    result["width"] = image.width();
    result["height"] = image.height();

    result["pixel_count"] =
        static_cast<qint64>(image.width()) *
        image.height();

    result["decoded_bytes"] =
        image.sizeInBytes();

    result["file_size"] =
        QFileInfo(path).size();

    result["checksum"] =
        QString::fromLatin1(
            hash.result().toHex());

    result["format"] =
        QString::fromLatin1(reader.format());

    std::cout << QJsonDocument(result)
        .toJson(QJsonDocument::Compact)
        .constData() << std::endl;

    return 0;
}
