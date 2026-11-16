// Demonstracja stylu Qt: typowe kontrolki Widgets (do porównań wyglądu).
// KAFEL_DEMO_PAGE=1|2|3 wybiera stronę (podstawowe / widoki / różne); KAFEL_DEMO_GRAB=/ścieżka.png zapisuje zrzut i kończy.
#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

static QWidget *basics()
{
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
    auto *list = new QListWidget; for (int i = 1; i <= 30; ++i) list->addItem(QString("Pozycja listy %1").arg(i));
    list->setCurrentRow(2);
    tabs->addTab(list, "Lista");
    tabs->addTab(new QTextEdit("Edytor tekstu\nz wieloma liniami"), "Tekst");
    tabs->addTab(new QLabel("Trzecia karta"), "Karta");
    g->addWidget(tabs, 4, 0, 1, 4);
    auto *box = new QGroupBox("Grupa"); auto *bl = new QGridLayout(box); bl->addWidget(new QLabel("Zawartość grupy"));
    g->addWidget(box, 5, 0, 1, 4);
    return central;
}

static QWidget *views()
{
    auto *split = new QSplitter;
    auto *tree = new QTreeWidget; tree->setHeaderLabels({"Nazwa", "Rozmiar", "Typ"});
    for (int i = 0; i < 4; ++i) {
        auto *top = new QTreeWidgetItem({QString("Katalog %1").arg(i + 1), "—", "Folder"});
        for (int j = 0; j < 3; ++j) top->addChild(new QTreeWidgetItem({QString("plik_%1_%2.txt").arg(i).arg(j), "12 KB", "Tekst"}));
        tree->addTopLevelItem(top);
    }
    tree->expandAll(); tree->setCurrentItem(tree->topLevelItem(1)->child(1));
    auto *table = new QTableWidget(8, 3);
    table->setHorizontalHeaderLabels({"Kolumna A", "Kolumna B", "Kolumna C"});
    for (int r = 0; r < 8; ++r) for (int c = 0; c < 3; ++c) table->setItem(r, c, new QTableWidgetItem(QString("%1,%2").arg(r).arg(c)));
    table->setAlternatingRowColors(true); table->selectRow(2);
    split->addWidget(tree); split->addWidget(table);
    return split;
}

static QWidget *misc()
{
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    auto *cal = new QCalendarWidget; g->addWidget(cal, 0, 0, 3, 1);
    auto *tb = new QToolButton; tb->setText("Przycisk narzędziowy"); tb->setPopupMode(QToolButton::MenuButtonPopup);
    auto *m = new QMenu(tb); m->addAction("Akcja 1"); m->addAction("Akcja 2"); tb->setMenu(m);
    g->addWidget(tb, 0, 1);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); g->addWidget(bb, 1, 1);
    auto *vs = new QSlider(Qt::Vertical); vs->setValue(40); vs->setMinimumHeight(120); g->addWidget(vs, 2, 1);
    auto *ed = new QComboBox; ed->setEditable(true); ed->addItems({"Edytowalna lista", "Druga"}); g->addWidget(ed, 3, 0, 1, 2);
    auto *busy = new QProgressBar; busy->setRange(0, 0); g->addWidget(busy, 4, 0, 1, 2);
    auto *dis = new QLineEdit("Wyłączone pole"); dis->setEnabled(false); g->addWidget(dis, 5, 0, 1, 2);
    return w;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const int page = qEnvironmentVariableIntValue("KAFEL_DEMO_PAGE") ? qEnvironmentVariableIntValue("KAFEL_DEMO_PAGE") : 1;
    QMainWindow win;
    win.setWindowTitle("Demo stylu Qt");
    auto *mb = win.menuBar();
    auto *file = mb->addMenu("Plik");
    file->addAction("Otwórz…"); file->addAction("Zapisz"); file->addSeparator(); file->addAction("Zakończ");
    mb->addMenu("Edycja")->addAction("Kopiuj");
    auto *bar = win.addToolBar("Narzędzia");
    bar->addAction("Nowy"); bar->addAction("Otwórz"); bar->addSeparator(); bar->addAction("Zapisz");
    win.statusBar()->showMessage("Gotowe");
    win.setCentralWidget(page == 2 ? views() : page == 3 ? misc() : basics());
    if (page == 2) {
        auto *dock = new QDockWidget("Panel boczny");
        dock->setWidget(new QLabel("Zawartość panelu"));
        win.addDockWidget(Qt::LeftDockWidgetArea, dock);
    }
    win.resize(700, 620);
    win.show();
    // KAFEL_DEMO_GRAB=plik.png – zrzut po 0,9 s i koniec; KAFEL_DEMO_GRAB_LATE=plik.png – do tego drugi zrzut po 4 s
    // (test zmiany motywu na żywo: między zrzutami test zmienia ustawienia Kafla)
    const QString grab = qEnvironmentVariable("KAFEL_DEMO_GRAB"), late = qEnvironmentVariable("KAFEL_DEMO_GRAB_LATE");
    if (!grab.isEmpty())
        QTimer::singleShot(900, &app, [&] { win.grab().save(grab); if (late.isEmpty()) app.quit(); });
    if (!late.isEmpty())
        QTimer::singleShot(4000, &app, [&] { win.grab().save(late); app.quit(); });
    return app.exec();
}
