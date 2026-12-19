#pragma once

#include <QMainWindow>

class QTabWidget;

namespace g9
{

class MainWindow final : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    QTabWidget *tabs_;
};

} // namespace g9
