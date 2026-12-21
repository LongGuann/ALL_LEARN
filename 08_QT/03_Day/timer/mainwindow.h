#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPushButton>
#include <QTimer>
#include <QLabel>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void onSwitchPage(int pageIndex);
private:
    Ui::MainWindow *ui;

    int number_timer = 0;
    int rand_num_x;
    int rand_num_y;

    QTimer *timer;
    QPushButton *btn_timer;
    QStringList imgList;
    QLabel *imgLabel;
    int imgIndex = 0;
};
#endif // MAINWINDOW_H
