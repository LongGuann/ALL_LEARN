#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
// #include <QTimer>
#include <QStringList>


class QLabel;
class QLineEdit;
class QPushButton;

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

private slots:
    void onTextChanged(const QString &text);
    void onClicked();
    void onSwitchPage(int pageIndex);

    void onActionsettingToggled(bool arg1);



private:
    Ui::MainWindow *ui;

    QLineEdit *userEdit;
    QLineEdit *PassWd;
    QPushButton *eyeBtn;
    QPushButton * dis_and_hide;
    QPushButton *timerBtn;
    QTimer *timer;

    QLabel *imgLabel;
    QStringList imgList;
    int imgIndex = 0;
    int widgetIndex = 0;
};
#endif // MAINWINDOW_H
