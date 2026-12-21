#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QLineEdit>
#include <QString>
#include <QtTextToSpeech/QTextToSpeech>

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

    void onBtnClicked(const QString &text);

private:
    Ui::MainWindow *ui;

    QLineEdit *edit;
    QString op;                // 保存当前运算符："+" "-" "*" "/"
    QTextToSpeech *textSpeech;

    bool isFinished = false;

};
#endif // MAINWINDOW_H
