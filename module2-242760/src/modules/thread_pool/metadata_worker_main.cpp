#include <QCoreApplication>
#include <QImageReader>
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonDocument>
#include <QString>

#include <iostream>
#include <string>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    std::string input;

    if (!std::getline(std::cin, input))
    {
        std::cerr << "No image path received\n";
        return 1;
    }

    const QString path =
        QString::fromStdString(input);

    QImageReader reader(path);

    QJsonObject result;

    result["input_path"] = path;
    result["worker_pid"] =
        QCoreApplication::applicationPid();

    if (!reader.canRead())
    {
        result["success"] = false;
        result["error"] = reader.errorString();

        std::cout << QJsonDocument(result)
            .toJson(QJsonDocument::Compact)
            .constData() << std::endl;

        return 2;
    }

    const QSize size = reader.size();

    if (!size.isValid())
    {
        result["success"] = false;
        result["error"] = "Invalid image dimensions";

        std::cout << QJsonDocument(result)
            .toJson(QJsonDocument::Compact)
            .constData() << std::endl;

        return 3;
    }

    QFileInfo info(path);

    result["success"] = true;
    result["width"] = size.width();
    result["height"] = size.height();
    result["file_size"] = info.size();
    result["format"] =
        QString::fromLatin1(reader.format());

    std::cout << QJsonDocument(result)
        .toJson(QJsonDocument::Compact)
        .constData() << std::endl;

    return 0;
}
