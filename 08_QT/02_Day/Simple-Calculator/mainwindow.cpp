#include "mainwindow.h"
#include "ui_mainwindow.h"

// 按钮
#include <QPushButton>
// 单行输入框
#include <QLineEdit>
// 布局
#include <QGridLayout>
// 字体
#include <QFont>

#include <QDebug>

// 语音
#include <QtTextToSpeech/QTextToSpeech>

/*
    @file main - Simple-Calculator

*/
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // LineEdit
    edit = new QLineEdit(this);
    edit->setPlaceholderText("please cin data");
    edit->setReadOnly(true);               // Only clike put data
    edit->setAlignment(Qt::AlignRight);    // AlignRight

    // NUmber_Button
    QPushButton *btn_1 = new QPushButton("1", this);                // 1
    QPushButton *btn_2 = new QPushButton("2", this);                // 2
    QPushButton *btn_3 = new QPushButton("3", this);                // 3
    QPushButton *btn_4 = new QPushButton("4", this);                // 4
    QPushButton *btn_5 = new QPushButton("5", this);                // 5
    QPushButton *btn_6 = new QPushButton("6", this);                // 6
    QPushButton *btn_7 = new QPushButton("7", this);
    QPushButton *btn_8 = new QPushButton("8", this);
    QPushButton *btn_9 = new QPushButton("9", this);
    QPushButton *btn_0 = new QPushButton("0", this);

    // Mathematicl_Button
    QPushButton *btn_add = new QPushButton("+", this);              // +
    QPushButton *btn_subtraction = new QPushButton("-", this);      // -
    QPushButton *btn_multiplication = new QPushButton("*", this);   // *
    QPushButton *btn_division = new QPushButton("/", this);         // /
    QPushButton *btn_equal = new QPushButton("=", this);            // =

    // Rest_Button
    QPushButton *btn_rest = new QPushButton("C", this);             // c

    // Speech
    textSpeech = new QTextToSpeech(this);
    textSpeech->say("welcome to math");

    // Font
    QFont myFont_18("汉仪文黑", 18);
    edit->setFont(myFont_18);

    // GridLayout
    QGridLayout *grid_calculator = new QGridLayout(ui->centralwidget);

    grid_calculator->addWidget(edit,    0, 0, 1, 4);    // (0.0) and four-weight-row
    // first row
    grid_calculator->addWidget(btn_1,   1, 0, 1, 1);
    grid_calculator->addWidget(btn_2,   1, 1, 1, 1);
    grid_calculator->addWidget(btn_3,   1, 2, 1, 1);
    grid_calculator->addWidget(btn_add, 1, 3, 1, 1);
    // two row
    grid_calculator->addWidget(btn_4,   2, 0, 1, 1);
    grid_calculator->addWidget(btn_5,   2, 1, 1, 1);
    grid_calculator->addWidget(btn_6,   2, 2, 1, 1);
    grid_calculator->addWidget(btn_subtraction, 2, 3, 1, 1);
    // three row
    grid_calculator->addWidget(btn_7,   3, 0, 1, 1);
    grid_calculator->addWidget(btn_8,   3, 1, 1, 1);
    grid_calculator->addWidget(btn_9,   3, 2, 1, 1);
    grid_calculator->addWidget(btn_multiplication, 3, 3, 1, 1);
    // four row
    grid_calculator->addWidget(btn_rest,     4, 0, 1, 1);
    grid_calculator->addWidget(btn_0,        4, 1, 1, 1);
    grid_calculator->addWidget(btn_equal,    4, 2, 1, 1);
    grid_calculator->addWidget(btn_division, 4, 3, 1, 1);

    //
    QPushButton *allBtns[] = {
        btn_1, btn_2, btn_3, btn_add,
        btn_4, btn_5, btn_6, btn_subtraction,
        btn_7, btn_8, btn_9, btn_multiplication,
        btn_rest, btn_0, btn_equal, btn_division
    };

    for (QPushButton *btn : allBtns) {
        btn->setFont(myFont_18);
        connect(btn, &QPushButton::clicked, this, [this, btn]() {
            onBtnClicked(btn->text()); // 把按钮上的字（"1"、"+"、"C" 等）传进槽
        });
    }
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::onBtnClicked(const QString &text)
{
    // rest key "c"
    if (text == "C") {
        edit->clear();
        op.clear();
        isFinished = false;
        qDebug() << "clicked rest and clear data";
        return;
    }

    // Operators "+" "-" "*" "/"
    if (text == "+" || text == "-" || text == "*" || text == "/") {

        if(!edit->text().isEmpty() && edit->text() != "Error" && op.isEmpty()) {
            qDebug() << text;
            op = text;
            edit->setText(edit->text() + op);
            isFinished = false;
        }
        return;
    }

    // "="
    if (text == "=") {
        qDebug() << text;
        if (op.isEmpty()) return;

        // 按运算符拆分成左右两个数，例如 "12+36" -> ["12", "36"]

        QString expr = edit->text();
        int pos = expr.indexOf(op, 1);
        if (pos == -1 || pos == expr.size() - 1) return;// 从第 1 位开始找，跳过首位的 '-

        double a = expr.left(pos).toDouble();
        double b = expr.mid(pos + 1).toDouble();
        double res = 0;

        if(op == "+") {
            res = a + b;
            isFinished = true;
        }
        else if(op == "-") {
            res = a - b;
            isFinished = true;
        }
        else if(op == "*") {
            res = a * b;
            isFinished = true;
        }
        else if(op == "/") {
            if(b == 0) {
                edit->setText("Error");
                qDebug() << "Error";
                op.clear();
                isFinished = false;
                return;
            }
            res = a / b;
            isFinished = true;
        }
        edit->setText(QString::number(res));
        qDebug() << "result = " << res;
        op.clear();
        return;
    }

    // clicked 0 ~ 9
    if(text <= "9" && text >= "0") {
        if (edit->text() == "Error" || isFinished == true) {
            edit->clear();
        }
        textSpeech->say(text);
        qDebug() << text;
        edit->setText(edit->text() + text);
        isFinished = false;
    }
}
