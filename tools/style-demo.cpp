// Demonstracja stylu Qt: typowe kontrolki Widgets (do porównań wyglądu). Użycie: kafel-style-demo [--dark]
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextEdit>
#include <QMainWindow>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QMainWindow win;
    win.setWindowTitle("Demo stylu Qt");
    auto *mb = win.menuBar();
    auto *file = mb->addMenu("Plik");
    file->addAction("Otwórz…");
    file->addAction("Zapisz");
    file->addSeparator();
    file->addAction("Zakończ");
    mb->addMenu("Edycja")->addAction("Kopiuj");

    auto *central = new QWidget;
    auto *g = new QGridLayout(central);
    auto *b1 = new QPushButton("Zwykły przycisk");
    auto *b2 = new QPushButton("Domyślny"); b2->setDefault(true);
    auto *b3 = new QPushButton("Wyłączony"); b3->setEnabled(false);
    auto *b4 = new QPushButton("Przełącznik"); b4->setCheckable(true); b4->setChecked(true);
    g->addWidget(b1, 0, 0); g->addWidget(b2, 0, 1); g->addWidget(b3, 0, 2); g->addWidget(b4, 0, 3);
    auto *le = new QLineEdit("Pole tekstowe"); g->addWidget(le, 1, 0, 1, 2);
    auto *combo = new QComboBox; combo->addItems({"Lista rozwijana", "Druga pozycja"}); g->addWidget(combo, 1, 2);
    auto *spin = new QSpinBox; spin->setValue(42); g->addWidget(spin, 1, 3);
    auto *cb1 = new QCheckBox("Zaznaczone"); cb1->setChecked(true);
    auto *cb2 = new QCheckBox("Niezaznaczone");
    auto *rb1 = new QRadioButton("Wybrane"); rb1->setChecked(true);
    auto *rb2 = new QRadioButton("Inne");
    g->addWidget(cb1, 2, 0); g->addWidget(cb2, 2, 1); g->addWidget(rb1, 2, 2); g->addWidget(rb2, 2, 3);
    auto *sl = new QSlider(Qt::Horizontal); sl->setValue(60); g->addWidget(sl, 3, 0, 1, 2);
    auto *pb = new QProgressBar; pb->setValue(65); g->addWidget(pb, 3, 2, 1, 2);
    auto *tabs = new QTabWidget;
    auto *list = new QListWidget; for (int i = 1; i <= 12; ++i) list->addItem(QString("Pozycja listy %1").arg(i));
    list->setCurrentRow(2);
    tabs->addTab(list, "Lista");
    tabs->addTab(new QTextEdit("Edytor tekstu\nz wieloma liniami"), "Tekst");
    tabs->addTab(new QLabel("Trzecia karta"), "Karta");
    g->addWidget(tabs, 4, 0, 1, 4);
    auto *box = new QGroupBox("Grupa"); auto *bl = new QGridLayout(box); bl->addWidget(new QLabel("Zawartość grupy"));
    g->addWidget(box, 5, 0, 1, 4);
    win.setCentralWidget(central);
    win.resize(640, 560);
    win.show();
    // KAFEL_DEMO_GRAB=/ścieżka.png – zapisz zrzut okna i zakończ (testy bez ekranu)
    const QString grab = qEnvironmentVariable("KAFEL_DEMO_GRAB");
    if (!grab.isEmpty())
        QTimer::singleShot(900, &app, [&] { win.grab().save(grab); app.quit(); });
    return app.exec();
}
