#include "calculator.hpp"

#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>
#include <cmath>
#include <limits>

namespace {
QString number(double value) { return QString::fromStdString(calc::formatNumber(value)); }
QString normalized(QString text) {
    return text.replace(QChar(0x2212), '-').replace(QChar(0x00d7), '*')
        .replace(QChar(0x00f7), '/').replace(QChar(0x03c0), "pi");
}
QPushButton* button(const QString& text, QLayout* layout, const std::function<void()>& action) {
    auto* result = new QPushButton(text);
    result->setMinimumHeight(36);
    layout->addWidget(result);
    QObject::connect(result, &QPushButton::clicked, result, action);
    return result;
}
QLineEdit* input(const QString& placeholder) {
    auto* edit = new QLineEdit;
    edit->setPlaceholderText(placeholder);
    edit->setMaxLength(4096);
    edit->setMinimumHeight(42);
    return edit;
}
QLabel* output() {
    auto* label = new QLabel("0");
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setObjectName("result");
    return label;
}
struct PlotData {
    QVector<QPointF> points;
    QString error;
    int valid = 0;
};
class Plot : public QWidget {
public:
    Plot() { setMinimumSize(320, 260); }
    PlotData data;
    double xmin = -10, xmax = 10, ymin = -5, ymax = 5;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#ffffff"));
        p.setRenderHint(QPainter::Antialiasing);
        QRectF area = QRectF(rect()).adjusted(60, 22, -24, -40);
        auto map = [&](double x, double y) {
            return QPointF(area.left() + (x - xmin) / (xmax - xmin) * area.width(),
                           area.bottom() - (y - ymin) / (ymax - ymin) * area.height());
        };
        for (int i = 0; i <= 10; ++i) {
            double x = xmin + (xmax - xmin) * i / 10.;
            double y = ymin + (ymax - ymin) * i / 10.;
            p.setPen(QColor("#e5e9f0"));
            p.drawLine(map(x, ymin), map(x, ymax));
            p.drawLine(map(xmin, y), map(xmax, y));
            if (i % 2 == 0) {
                p.setPen(QColor("#516078"));
                p.drawText(QRectF(map(x, ymin).x() - 35, area.bottom() + 8, 70, 24),
                           Qt::AlignCenter, QString::number(x, 'g', 4));
                p.drawText(QRectF(0, map(xmin, y).y() - 12, 54, 24),
                           Qt::AlignRight | Qt::AlignVCenter, QString::number(y, 'g', 4));
            }
        }
        p.save();
        p.setClipRect(area);
        p.setPen(QPen(QColor("#7b879a"), 1.5));
        if (xmin <= 0 && xmax >= 0) p.drawLine(map(0, ymin), map(0, ymax));
        if (ymin <= 0 && ymax >= 0) p.drawLine(map(xmin, 0), map(xmax, 0));
        p.setPen(QPen(QColor("#2563eb"), 2));
        QPointF previous;
        bool connected = false;
        for (const auto& point : data.points) {
            // Do not join undefined points or segments crossing a large discontinuity.
            if (!std::isfinite(point.y()) || point.y() < ymin || point.y() > ymax) {
                connected = false;
                continue;
            }
            const QPointF pixel = map(point.x(), point.y());
            if (connected && std::abs(pixel.y() - previous.y()) < area.height() * .75)
                p.drawLine(previous, pixel);
            previous = pixel;
            connected = true;
        }
        p.restore();
        if (data.points.isEmpty()) {
            p.setPen(QColor("#516078"));
            p.drawText(area, Qt::AlignCenter, "Введите функцию и нажмите «Построить»");
        }
    }
};
class CalculatorWindow : public QMainWindow {
public:
    CalculatorWindow() {
        setWindowTitle("Калькулятор · Qt");
        resize(900, 760);
        auto* central = new QWidget;
        auto* layout = new QVBoxLayout(central);
        auto* heading = new QLabel("Калькулятор");
        heading->setStyleSheet("font-size: 26px; font-weight: 600; padding: 8px;");
        layout->addWidget(heading);
        tabs = new QTabWidget;
        layout->addWidget(tabs);
        scientific();
        programmer();
        graph();
        setCentralWidget(central);
        statusBar()->showMessage("Готово. Enter — вычислить. Дробные числа вводите через точку.");
    }
private:
    QTabWidget* tabs = nullptr;
    double ans = 0, memory = 0;
    bool resultValid = false;
    QLineEdit* expression = nullptr;
    QLabel* answer = nullptr;
    QComboBox* angles = nullptr;
    QListWidget* history = nullptr;
    QFutureWatcher<PlotData>* watcher = nullptr;
    calc::AngleUnit angle(QComboBox* combo) const {
        return combo->currentIndex() == 0 ? calc::AngleUnit::Degrees : calc::AngleUnit::Radians;
    }
    QComboBox* anglePicker() {
        auto* combo = new QComboBox;
        combo->addItems({"Градусы (DEG)", "Радианы (RAD)"});
        return combo;
    }
    void showError(const std::exception& e) {
        statusBar()->showMessage(QString::fromUtf8(e.what()));
    }
    void calculate() {
        try {
            auto text = normalized(expression->text());
            double value = calc::ScientificCalculator(angle(angles)).evaluate(text.toStdString(), 0, ans);
            ans = value;
            resultValid = true;
            answer->setText(number(value));
            auto* item = new QListWidgetItem(text + " = " + number(value), history);
            item->setData(Qt::UserRole, text);
            item->setData(Qt::UserRole + 1, angles->currentIndex());
            item->setData(Qt::UserRole + 2, value);
            if (history->count() > 100) delete history->takeItem(0);
            history->scrollToBottom();
            statusBar()->showMessage("Вычислено. ans содержит последний результат.");
        } catch (const calc::CalcError& e) {
            resultValid = false;
            answer->setText("Ошибка");
            showError(e);
            expression->setFocus();
            expression->setCursorPosition(static_cast<int>(e.position()));
        }
    }
    void keypad(QVBoxLayout* layout, QLineEdit* edit, const QStringList& keys, int columns) {
        auto* grid = new QGridLayout;
        layout->addLayout(grid);
        for (int i = 0; i < keys.size(); ++i) {
            const auto key = keys[i];
            auto* b = new QPushButton(key);
            b->setMinimumHeight(38);
            grid->addWidget(b, i / columns, i % columns);
            connect(b, &QPushButton::clicked, edit, [edit, key] {
                edit->insert(key);
                edit->setFocus();
            });
        }
    }
    void scientific() {
        auto* page = new QWidget;
        auto* layout = new QVBoxLayout(page);
        auto* options = new QHBoxLayout;
        angles = anglePicker();
        options->addWidget(angles);
        options->addStretch();
        auto* memoryLabel = new QLabel("M: 0");
        options->addWidget(memoryLabel);
        layout->addLayout(options);
        expression = input("Например: sin(30) + sqrt(16) или 2^8");
        layout->addWidget(expression);
        answer = output();
        layout->addWidget(answer);
        auto* actions = new QHBoxLayout;
        layout->addLayout(actions);
        button("Вычислить =", actions, [this] { calculate(); });
        button("C", actions, [this] { expression->clear(); answer->setText("0"); resultValid = false; expression->setFocus(); });
        button("⌫", actions, [this] { expression->backspace(); expression->setFocus(); });
        button("Копировать", actions, [this] { if (resultValid) QApplication::clipboard()->setText(number(ans)); });
        connect(expression, &QLineEdit::returnPressed, this, [this] { calculate(); });
        auto* memories = new QHBoxLayout;
        layout->addLayout(memories);
        button("MC", memories, [this, memoryLabel] { memory = 0; memoryLabel->setText("M: 0"); });
        button("MR", memories, [this] { expression->insert("(" + QString::number(memory, 'g', 17) + ")"); expression->setFocus(); });
        for (int sign : {1, -1}) button(sign == 1 ? "M+" : "M−", memories, [this, memoryLabel, sign] {
            if (!resultValid) { statusBar()->showMessage("Сначала вычислите выражение."); return; }
            double next = memory + sign * ans;
            if (!calc::Math::isFinite(next)) { statusBar()->showMessage("Переполнение памяти."); return; }
            memory = next;
            memoryLabel->setText("M: " + number(memory));
        });
        keypad(layout, expression, {"sin(", "cos(", "tan(", "sqrt(", "ln(", "log(",
            "asin(", "acos(", "atan(", "abs(", "exp(", "pow(",
            "7", "8", "9", "/", "(", ")", "4", "5", "6", "*", "^", "!",
            "1", "2", "3", "-", "pi", "e", "0", ".", ",", "+", "%", "ans"}, 6);
        auto* hint = new QLabel("^ — степень; ! — факториал; % — остаток; pow(2,3) = 8. Двойной щелчок по истории возвращает выражение.");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        history = new QListWidget;
        layout->addWidget(history, 1);
        connect(history, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
            expression->setText(item->data(Qt::UserRole).toString());
            angles->setCurrentIndex(item->data(Qt::UserRole + 1).toInt());
            expression->setFocus();
        });
        auto* historyActions = new QHBoxLayout;
        layout->addLayout(historyActions);
        button("Вставить результат", historyActions, [this] {
            if (auto* item = history->currentItem()) {
                expression->insert("(" + QString::number(item->data(Qt::UserRole + 2).toDouble(), 'g', 17) + ")");
                expression->setFocus();
            } else statusBar()->showMessage("Выберите запись в истории.");
        });
        button("Очистить историю", historyActions, [this] { history->clear(); });
        tabs->addTab(page, "Инженерный");
    }
    void programmer() {
        auto* page = new QWidget;
        auto* layout = new QVBoxLayout(page);
        auto* controls = new QHBoxLayout;
        auto* base = new QComboBox;
        for (int value : {10, 16, 2, 8}) base->addItem(QString("База %1").arg(value), value);
        auto* bits = new QComboBox;
        for (int value : {64, 32, 16, 8}) bits->addItem(QString("%1 бит").arg(value), value);
        controls->addWidget(base); controls->addWidget(bits); controls->addStretch();
        layout->addLayout(controls);
        auto* edit = input("Например: (0xFF & 0x0F) << 2");
        layout->addWidget(edit);
        auto* result = output();
        layout->addWidget(result);
        auto* formats = new QPlainTextEdit;
        formats->setReadOnly(true);
        auto run = [this, edit, result, formats, base, bits] {
            try {
                unsigned width = bits->currentData().toUInt();
                unsigned radix = base->currentData().toUInt();
                auto value = calc::ProgrammerCalculator().evaluate(normalized(edit->text()).toStdString(), width, radix);
                result->setText(QString::fromStdString(calc::ProgrammerCalculator::format(value, radix, width)));
                QString rows;
                for (int b : {16, 10, 8, 2}) rows += QString("BASE %1: %2\n").arg(b).arg(QString::fromStdString(calc::ProgrammerCalculator::format(value, b, width)));
                rows += "SIGNED: " + QString::fromStdString(calc::ProgrammerCalculator::signedDecimal(value, width));
                formats->setPlainText(rows);
                statusBar()->showMessage("Вычислено. Арифметика беззнаковая, переполнение по модулю выбранной разрядности.");
            } catch (const std::exception& e) { result->setText("Ошибка"); formats->clear(); showError(e); }
        };
        auto* actions = new QHBoxLayout;
        layout->addLayout(actions);
        button("Вычислить =", actions, run);
        button("C", actions, [edit, result, formats] { edit->clear(); result->setText("0"); formats->clear(); edit->setFocus(); });
        button("⌫", actions, [edit] { edit->backspace(); edit->setFocus(); });
        connect(edit, &QLineEdit::returnPressed, this, run);
        auto invalidate = [result, formats] { result->setText("—"); formats->clear(); };
        connect(base, qOverload<int>(&QComboBox::currentIndexChanged), this, invalidate);
        connect(bits, qOverload<int>(&QComboBox::currentIndexChanged), this, invalidate);
        keypad(layout, edit, {"A", "B", "C", "D", "E", "F", "7", "8", "9", "&", "|", "^",
            "4", "5", "6", "<<", ">>", "~", "1", "2", "3", "+", "-", "*", "0", "(", ")", "/", "%", "0x"}, 6);
        auto* hint = new QLabel("^ — XOR; & — AND; | — OR; ~ — NOT. Все числа, включая сдвиг, читаются в выбранной базе. Префиксы: 0x, 0b, 0o.");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        layout->addWidget(formats, 1);
        tabs->addTab(page, "Программист");
    }
    void graph() {
        auto* page = new QWidget;
        auto* layout = new QVBoxLayout(page);
        auto* function = input("Например: sin(x), x^2 или 1/x");
        function->setMaxLength(512);
        function->setText("sin(x)");
        layout->addWidget(function);
        auto* units = anglePicker();
        units->setCurrentIndex(1);
        layout->addWidget(units);
        auto* ranges = new QGridLayout;
        layout->addLayout(ranges);
        QList<QDoubleSpinBox*> limits;
        const QStringList labels = {"X от", "X до", "Y от", "Y до"};
        const double defaults[] = {-10, 10, -5, 5};
        for (int i = 0; i < 4; ++i) {
            auto* spin = new QDoubleSpinBox;
            spin->setLocale(QLocale::c());
            spin->setRange(-1e8, 1e8);
            spin->setDecimals(6);
            spin->setValue(defaults[i]);
            ranges->addWidget(new QLabel(labels[i]), i / 2, (i % 2) * 2);
            ranges->addWidget(spin, i / 2, (i % 2) * 2 + 1);
            limits.append(spin);
        }
        auto* plot = new Plot;
        auto* draw = new QPushButton("Построить");
        draw->setMinimumHeight(40);
        layout->addWidget(draw);
        layout->addWidget(plot, 1);
        auto* hint = new QLabel("График строится по 1001 точке. Разрывы и слишком узкие особенности могут быть пропущены; меняйте диапазон для уточнения.");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        watcher = new QFutureWatcher<PlotData>(this);
        auto run = [this, function, units, limits, plot, draw] {
            if (watcher->isRunning()) return;
            double xmin = limits[0]->value(), xmax = limits[1]->value();
            double ymin = limits[2]->value(), ymax = limits[3]->value();
            if (xmin >= xmax || ymin >= ymax) { statusBar()->showMessage("Начало каждого диапазона должно быть меньше конца."); return; }
            const auto text = normalized(function->text()).toStdString();
            if (text.empty()) { statusBar()->showMessage("Введите функцию."); return; }
            plot->xmin = xmin; plot->xmax = xmax; plot->ymin = ymin; plot->ymax = ymax;
            plot->data = {}; plot->update();
            draw->setEnabled(false);
            function->setEnabled(false); units->setEnabled(false);
            for (auto* limit : limits) limit->setEnabled(false);
            draw->setText("Вычисление…");
            const auto unit = angle(units);
            const double last = ans;
            watcher->setFuture(QtConcurrent::run([text, xmin, xmax, unit, last] {
                PlotData result;
                calc::ScientificCalculator calculator(unit);
                for (int i = 0; i <= 1000; ++i) {
                    const double x = xmin + (xmax - xmin) * i / 1000.;
                    double y = std::numeric_limits<double>::quiet_NaN();
                    try { y = calculator.evaluate(text, x, last); ++result.valid; }
                    catch (const std::exception& e) { if (result.error.isEmpty()) result.error = QString::fromUtf8(e.what()); }
                    result.points.append(QPointF(x, y));
                }
                return result;
            }));
        };
        connect(draw, &QPushButton::clicked, this, run);
        connect(function, &QLineEdit::returnPressed, this, run);
        connect(watcher, &QFutureWatcher<PlotData>::finished, this, [this, plot, draw, function, units, limits] {
            function->setEnabled(true); units->setEnabled(true);
            for (auto* limit : limits) limit->setEnabled(true);
            plot->data = watcher->result(); plot->update();
            draw->setEnabled(true); draw->setText("Построить");
            statusBar()->showMessage(plot->data.valid == 0 ? "Нет определённых точек: " + plot->data.error
                : QString("Построено: %1 из 1001 точек.").arg(plot->data.valid));
        });
        tabs->addTab(page, "График функции");
    }
};
}
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Calculator");
    app.setApplicationVersion("2.0");
    app.setStyle("Fusion");
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#f4f6fb"));
    palette.setColor(QPalette::WindowText, QColor("#17243b"));
    palette.setColor(QPalette::Base, Qt::white);
    palette.setColor(QPalette::Text, QColor("#17243b"));
    palette.setColor(QPalette::Button, QColor("#e8edf5"));
    palette.setColor(QPalette::ButtonText, QColor("#17243b"));
    palette.setColor(QPalette::Highlight, QColor("#2563eb"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(palette);
    app.setStyleSheet("QWidget { font-size: 14px; } QMainWindow { background: #f4f6fb; }"
        "QLineEdit, QPlainTextEdit, QListWidget { background: white; color: #17243b; border: 1px solid #cbd5e1; border-radius: 5px; padding: 6px; }"
        "QPushButton { padding: 5px 12px; } QLabel#result { font-size: 24px; font-weight: 600; padding: 12px; }");
    CalculatorWindow window;
    window.show();
    return app.exec();
}
