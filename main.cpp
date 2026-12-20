#include <QApplication>
#include <QMainWindow>
#include <QAbstractItemView>
#include <QColor>
#include <QFont>
#include <QStringList>
#include <QWidget>
#include <QDialog>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QTextEdit>
#include <QDateTimeEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QProgressBar>
#include <QMessageBox>
#include <QInputDialog>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSplitter>
#include <QFrame>
#include <QListWidget>
#include <QGroupBox>
#include <QDateTime>
#include <QSet>
#include <QUuid>
#include <algorithm>

struct Task {
    QString id, title, description;
    QDateTime deadline;
    bool done = false;
    bool reminded = false;
};

struct Goal {
    QString id, title, description, status;
    QDateTime deadline;
    QList<Task> tasks;
};

static QString makeId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

class GoalDialog : public QDialog {
public:
    QLineEdit *title;
    QTextEdit *description;
    QDateTimeEdit *deadline;
    QComboBox *status;
    GoalDialog(QWidget *parent, const Goal *goal = nullptr) : QDialog(parent) {
        setWindowTitle(goal ? "Редактирование цели" : "Новая цель");
        setMinimumWidth(440);
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        title = new QLineEdit;
        description = new QTextEdit;
        description->setMinimumHeight(90);
        deadline = new QDateTimeEdit(QDateTime::currentDateTime().addDays(14));
        deadline->setCalendarPopup(true);
        deadline->setDisplayFormat("dd.MM.yyyy HH:mm");
        status = new QComboBox;
        status->addItems({"Создана", "Активна", "Завершена", "Отменена"});
        form->addRow("Название", title);
        form->addRow("Описание", description);
        form->addRow("Срок выполнения", deadline);
        form->addRow("Статус", status);
        layout->addLayout(form);
        auto *buttons = new QHBoxLayout;
        auto *save = new QPushButton("Сохранить");
        auto *cancel = new QPushButton("Отмена");
        buttons->addStretch(); buttons->addWidget(cancel); buttons->addWidget(save);
        layout->addLayout(buttons);
        connect(save, &QPushButton::clicked, this, [this] {
            if (title->text().trimmed().isEmpty()) { QMessageBox::warning(this, "Проверка", "Введите название цели."); return; }
            accept();
        });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        if (goal) {
            title->setText(goal->title); description->setPlainText(goal->description);
            deadline->setDateTime(goal->deadline); status->setCurrentText(goal->status);
        }
    }
};

class TaskDialog : public QDialog {
public:
    QLineEdit *title;
    QTextEdit *description;
    QDateTimeEdit *deadline;
    TaskDialog(QWidget *parent, const Task *task = nullptr) : QDialog(parent) {
        setWindowTitle(task ? "Редактирование задачи" : "Новая задача");
        setMinimumWidth(440);
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        title = new QLineEdit;
        description = new QTextEdit; description->setMinimumHeight(90);
        deadline = new QDateTimeEdit(QDateTime::currentDateTime().addDays(1));
        deadline->setCalendarPopup(true); deadline->setDisplayFormat("dd.MM.yyyy HH:mm");
        form->addRow("Название", title); form->addRow("Описание", description); form->addRow("Срок", deadline);
        layout->addLayout(form);
        auto *buttons = new QHBoxLayout; auto *save = new QPushButton("Сохранить"); auto *cancel = new QPushButton("Отмена");
        buttons->addStretch(); buttons->addWidget(cancel); buttons->addWidget(save); layout->addLayout(buttons);
        connect(save, &QPushButton::clicked, this, [this] {
            if (title->text().trimmed().isEmpty()) { QMessageBox::warning(this, "Проверка", "Введите название задачи."); return; }
            accept();
        });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        if (task) { title->setText(task->title); description->setPlainText(task->description); deadline->setDateTime(task->deadline); }
    }
};

class MainWindow : public QMainWindow {
    QList<Goal> goals;
    QString dataPath;
    QStackedWidget *pages;
    QWidget *homePage, *goalsPage, *reportPage;
    QTableWidget *homeGoalTable, *goalTable, *taskTable, *reportTable;
    QComboBox *goalFilter;
    QLabel *selectedTitle, *selectedDescription, *selectedDeadline, *selectedProgress;
    QProgressBar *progressBar;
    QString selectedGoalId;
    QTimer reminderTimer;
    QSet<QString> shownReminders;

    Goal *findGoal(const QString &id) {
        for (auto &goal : goals) if (goal.id == id) return &goal;
        return nullptr;
    }
    int progress(const Goal &goal) const {
        if (goal.tasks.isEmpty()) return 0;
        int done = 0; for (const auto &task : goal.tasks) if (task.done) ++done;
        return qRound(done * 100.0 / goal.tasks.size());
    }
    QString statusText(const Goal &goal) const { return goal.status; }
    void save() {
        QJsonArray array;
        for (const auto &goal : goals) {
            QJsonObject g; g["id"] = goal.id; g["title"] = goal.title; g["description"] = goal.description;
            g["status"] = goal.status; g["deadline"] = goal.deadline.toString(Qt::ISODate);
            QJsonArray tasks;
            for (const auto &task : goal.tasks) {
                QJsonObject t; t["id"] = task.id; t["title"] = task.title; t["description"] = task.description;
                t["deadline"] = task.deadline.toString(Qt::ISODate); t["done"] = task.done; t["reminded"] = task.reminded;
                tasks.append(t);
            }
            g["tasks"] = tasks; array.append(g);
        }
        QFile file(dataPath);
        if (file.open(QIODevice::WriteOnly)) { file.write(QJsonDocument(array).toJson(QJsonDocument::Indented)); file.close(); }
    }
    void load() {
        QFile file(dataPath);
        if (!file.exists() || !file.open(QIODevice::ReadOnly)) return;
        QJsonArray array = QJsonDocument::fromJson(file.readAll()).array(); file.close();
        for (const auto &value : array) {
            QJsonObject g = value.toObject(); Goal goal;
            goal.id = g["id"].toString(); goal.title = g["title"].toString(); goal.description = g["description"].toString();
            goal.status = g["status"].toString("Создана"); goal.deadline = QDateTime::fromString(g["deadline"].toString(), Qt::ISODate);
            for (const auto &tv : g["tasks"].toArray()) {
                QJsonObject t = tv.toObject(); Task task; task.id = t["id"].toString(); task.title = t["title"].toString();
                task.description = t["description"].toString(); task.deadline = QDateTime::fromString(t["deadline"].toString(), Qt::ISODate);
                task.done = t["done"].toBool(); task.reminded = t["reminded"].toBool(); goal.tasks.append(task);
            }
            goals.append(goal);
        }
    }
    void seedData() {
        if (!goals.isEmpty()) return;
        auto add = [this](QString name, QString desc, int days, QString state, QStringList steps, int doneCount) {
            Goal g; g.id = makeId(); g.title = name; g.description = desc; g.deadline = QDateTime::currentDateTime().addDays(days); g.status = state;
            for (int i = 0; i < steps.size(); ++i) { Task t; t.id = makeId(); t.title = steps[i]; t.description = "Этап достижения цели: " + steps[i]; t.deadline = QDateTime::currentDateTime().addDays((i + 1) * qMax(1, days / (steps.size() + 1))); t.done = i < doneCount; g.tasks.append(t); }
            goals.append(g);
        };
        add("Подготовиться к экзамену по информатике", "Повторить материал и уверенно решить пробный вариант.", 30, "Завершена", {"Повторить теорию", "Изучить основные алгоритмы", "Решить практические задания"}, 3);
        add("Выучить английский до уровня B1", "Постепенно развить чтение, аудирование и разговорную речь.", 45, "Активна", {"Пройти входной тест", "Составить план обучения", "Выучить базовые слова", "Повторить времена", "Прочитать адаптированную книгу"}, 0);
        add("Создать мобильное приложение", "Разработать и проверить собственный проект.", 60, "Активна", {"Определить идею", "Составить список функций", "Создать прототип", "Реализовать основные экраны", "Провести тестирование", "Подготовить презентацию"}, 3);
        add("Подготовить исследовательский проект", "Собрать материалы и оформить результаты исследования.", 40, "Активна", {"Выбрать тему", "Изучить источники", "Сформулировать гипотезу", "Провести исследование", "Оформить результаты"}, 4);
        add("Организовать книжный клуб", "Подготовить встречи и список литературы.", 20, "Отменена", {"Выбрать формат", "Составить список книг"}, 0);
        save();
    }
    QPushButton *actionButton(const QString &text, const QString &color = "#d9468f") {
        auto *button = new QPushButton(text); button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QString("QPushButton{background:%1;color:white;border:0;border-radius:9px;padding:10px 15px;font-weight:600;} QPushButton:hover{background:#a92d70;}").arg(color));
        return button;
    }
    QWidget *makeHome() {
        auto *page = new QWidget; auto *layout = new QVBoxLayout(page); layout->setContentsMargins(28, 24, 28, 24); layout->setSpacing(18);
        auto *heading = new QLabel("Твой код будущего"); heading->setObjectName("pageTitle");
        auto *subtitle = new QLabel("Большие результаты начинаются с маленьких шагов"); subtitle->setObjectName("muted");
        layout->addWidget(heading); layout->addWidget(subtitle);
        auto *stats = new QHBoxLayout;
        auto makeStat = [](QString name) { auto *box = new QFrame; box->setObjectName("statCard"); auto *l = new QVBoxLayout(box); auto *v = new QLabel("0"); v->setObjectName("statValue"); auto *n = new QLabel(name); n->setObjectName("muted"); l->addWidget(v); l->addWidget(n); return box; };
        stats->addWidget(makeStat("Всего целей")); stats->addWidget(makeStat("Активных")); stats->addWidget(makeStat("Завершённых")); layout->addLayout(stats);
        auto *row = new QHBoxLayout;
        auto *label = new QLabel("Мои цели");
        label->setObjectName("sectionTitle");
        auto *newGoalButton = actionButton("+ Новая цель");
        row->addWidget(label);
        row->addStretch();
        row->addWidget(newGoalButton);
        layout->addLayout(row);
        homeGoalTable = new QTableWidget(0, 4); homeGoalTable->setHorizontalHeaderLabels({"Цель", "Статус", "Срок", "Прогресс"}); homeGoalTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); homeGoalTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents); homeGoalTable->setSelectionBehavior(QAbstractItemView::SelectRows); homeGoalTable->setEditTriggers(QAbstractItemView::NoEditTriggers); homeGoalTable->verticalHeader()->hide(); homeGoalTable->setAlternatingRowColors(true);
        layout->addWidget(homeGoalTable);
        connect(newGoalButton, &QPushButton::clicked, this, [this] { addGoal(); });
        connect(homeGoalTable, &QTableWidget::cellDoubleClicked, this, [this](int r, int) { if (r >= 0 && r < goals.size()) { selectedGoalId = goals[r].id; pages->setCurrentWidget(goalsPage); refreshAll(); } });
        return page;
    }
    QWidget *makeGoals() {
        auto *page = new QWidget; auto *layout = new QVBoxLayout(page); layout->setContentsMargins(28, 24, 28, 24); layout->setSpacing(14);
        auto *heading = new QLabel("Цели и этапы"); heading->setObjectName("pageTitle"); layout->addWidget(heading);
        auto *split = new QSplitter; auto *left = new QWidget; auto *ll = new QVBoxLayout(left);
        auto *buttons = new QHBoxLayout; auto *add = actionButton("+ Цель"); auto *edit = actionButton("Изменить", "#55516f"); auto *copy = actionButton("Копировать", "#55516f"); auto *del = actionButton("Удалить", "#9b3b52"); buttons->addWidget(add); buttons->addWidget(edit); buttons->addWidget(copy); buttons->addWidget(del); ll->addLayout(buttons);
        goalTable = new QTableWidget(0, 3); goalTable->setHorizontalHeaderLabels({"Название", "Статус", "Прогресс"}); goalTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); goalTable->setSelectionBehavior(QAbstractItemView::SelectRows); goalTable->setEditTriggers(QAbstractItemView::NoEditTriggers); goalTable->verticalHeader()->hide(); ll->addWidget(goalTable);
        auto *right = new QWidget; auto *rl = new QVBoxLayout(right); selectedTitle = new QLabel("Выберите цель"); selectedTitle->setObjectName("sectionTitle"); selectedDescription = new QLabel; selectedDescription->setWordWrap(true); selectedDeadline = new QLabel; selectedProgress = new QLabel; progressBar = new QProgressBar; progressBar->setRange(0, 100);
        rl->addWidget(selectedTitle); rl->addWidget(selectedDescription); rl->addWidget(selectedDeadline); rl->addWidget(selectedProgress); rl->addWidget(progressBar);
        auto *taskButtons = new QHBoxLayout; auto *taskAdd = actionButton("+ Задача"); auto *taskEdit = actionButton("Изменить", "#55516f"); auto *taskCopy = actionButton("Копировать", "#55516f"); auto *taskDel = actionButton("Удалить", "#9b3b52"); taskButtons->addWidget(taskAdd); taskButtons->addWidget(taskEdit); taskButtons->addWidget(taskCopy); taskButtons->addWidget(taskDel); rl->addLayout(taskButtons);
        taskTable = new QTableWidget(0, 3); taskTable->setHorizontalHeaderLabels({"Этап", "Срок", "Выполнено"}); taskTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); taskTable->setSelectionBehavior(QAbstractItemView::SelectRows); taskTable->setEditTriggers(QAbstractItemView::NoEditTriggers); taskTable->verticalHeader()->hide(); rl->addWidget(taskTable);
        split->addWidget(left); split->addWidget(right); split->setStretchFactor(0, 1); split->setStretchFactor(1, 2); layout->addWidget(split);
        connect(add, &QPushButton::clicked, this, &MainWindow::addGoal);
        connect(edit, &QPushButton::clicked, this, &MainWindow::editGoal);
        connect(copy, &QPushButton::clicked, this, &MainWindow::copyGoal);
        connect(del, &QPushButton::clicked, this, &MainWindow::deleteGoal);
        connect(goalTable, &QTableWidget::cellClicked, this, [this](int row, int) { if (row >= 0 && row < goals.size()) { selectedGoalId = goals[row].id; refreshTasks(); } });
        connect(taskAdd, &QPushButton::clicked, this, &MainWindow::addTask);
        connect(taskEdit, &QPushButton::clicked, this, &MainWindow::editTask);
        connect(taskCopy, &QPushButton::clicked, this, &MainWindow::copyTask);
        connect(taskDel, &QPushButton::clicked, this, &MainWindow::deleteTask);
        return page;
    }
    QWidget *makeReport() {
        auto *page = new QWidget; auto *layout = new QVBoxLayout(page); layout->setContentsMargins(28, 24, 28, 24);
        auto *heading = new QLabel("Динамика достижения целей"); heading->setObjectName("pageTitle"); layout->addWidget(heading);
        auto *filterRow = new QHBoxLayout; filterRow->addWidget(new QLabel("Цель:")); goalFilter = new QComboBox; filterRow->addWidget(goalFilter); filterRow->addStretch(); layout->addLayout(filterRow);
        reportTable = new QTableWidget(0, 4); reportTable->setHorizontalHeaderLabels({"Цель / этап", "Срок выполнения", "Статус этапа", "Прогресс цели"}); reportTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); reportTable->setEditTriggers(QAbstractItemView::NoEditTriggers); reportTable->verticalHeader()->hide(); layout->addWidget(reportTable);
        connect(goalFilter, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshReport(); }); return page;
    }
    void refreshHome() {
        if (!homeGoalTable || pages->currentWidget() != homePage) return;
        homeGoalTable->setRowCount(0); int active = 0, finished = 0;
        for (const auto &g : goals) { if (g.status == "Активна") ++active; if (g.status == "Завершена") ++finished; }
        auto cards = homePage->findChildren<QFrame*>("statCard");
        if (cards.size() >= 3) { cards[0]->findChild<QLabel*>("statValue")->setText(QString::number(goals.size())); cards[1]->findChild<QLabel*>("statValue")->setText(QString::number(active)); cards[2]->findChild<QLabel*>("statValue")->setText(QString::number(finished)); }
        for (const auto &g : goals) { int r = homeGoalTable->rowCount(); homeGoalTable->insertRow(r); homeGoalTable->setItem(r,0,new QTableWidgetItem(g.title)); homeGoalTable->setItem(r,1,new QTableWidgetItem(g.status)); homeGoalTable->setItem(r,2,new QTableWidgetItem(g.deadline.toString("dd.MM.yyyy"))); auto *bar = new QProgressBar; bar->setValue(progress(g)); homeGoalTable->setCellWidget(r,3,bar); }
    }
    void refreshGoals() {
        if (!goalTable || pages->currentWidget() != goalsPage) return;
        goalTable->setRowCount(0);
        for (const auto &g : goals) { int r = goalTable->rowCount(); goalTable->insertRow(r); goalTable->setItem(r,0,new QTableWidgetItem(g.title)); goalTable->setItem(r,1,new QTableWidgetItem(g.status)); goalTable->setItem(r,2,new QTableWidgetItem(QString::number(progress(g)) + "%")); }
        if (selectedGoalId.isEmpty() && !goals.isEmpty()) selectedGoalId = goals.first().id;
        refreshTasks();
    }
    void refreshTasks() {
        Goal *g = findGoal(selectedGoalId); if (!g) { taskTable->setRowCount(0); selectedTitle->setText("Выберите цель"); return; }
        selectedTitle->setText(g->title); selectedDescription->setText(g->description); selectedDeadline->setText("Срок: " + g->deadline.toString("dd.MM.yyyy HH:mm")); selectedProgress->setText("Прогресс: " + QString::number(progress(*g)) + "%"); progressBar->setValue(progress(*g));
        taskTable->setRowCount(0);
        for (const auto &t : g->tasks) { int r = taskTable->rowCount(); taskTable->insertRow(r); auto *name = new QTableWidgetItem(t.done ? "✓  " + t.title : t.title); if (t.done) { name->setForeground(QColor("#92929b")); name->setFont(QFont("Segoe UI", 9, QFont::Normal, true)); } taskTable->setItem(r,0,name); taskTable->setItem(r,1,new QTableWidgetItem(t.deadline.toString("dd.MM.yyyy HH:mm"))); auto *check = new QCheckBox; check->setChecked(t.done); check->setEnabled(!t.done || (r == 0 || g->tasks[r-1].done)); check->setToolTip("Следующие этапы доступны после предыдущих"); taskTable->setCellWidget(r,2,check); connect(check,&QCheckBox::toggled,this,[this,id=g->id,taskId=t.id](bool checked){ toggleTask(id,taskId,checked); }); }
    }
    void refreshReport() {
        if (!reportTable) return;
        QString filter = goalFilter->currentData().toString(); reportTable->setRowCount(0);
        for (const auto &g : goals) {
            if (g.status != "Активна" || (!filter.isEmpty() && g.id != filter)) continue;
            int r = reportTable->rowCount(); reportTable->insertRow(r); auto *goalItem = new QTableWidgetItem(g.title); goalItem->setFont(QFont("Segoe UI", 10, QFont::Bold)); reportTable->setItem(r,0,goalItem); reportTable->setItem(r,1,new QTableWidgetItem(g.deadline.toString("dd.MM.yyyy HH:mm"))); reportTable->setItem(r,2,new QTableWidgetItem("Цель активна")); reportTable->setItem(r,3,new QTableWidgetItem(QString::number(progress(g)) + "%"));
            for (int i=0;i<g.tasks.size();++i) { const auto &t=g.tasks[i]; r=reportTable->rowCount(); reportTable->insertRow(r); auto *item=new QTableWidgetItem("   " + t.title); if(t.done){item->setForeground(QColor("#9999a2")); QFont doneFont("Segoe UI",9); doneFont.setStrikeOut(true); item->setFont(doneFont);} else if (i==0 || g.tasks[i-1].done) item->setFont(QFont("Segoe UI",9,QFont::Bold)); reportTable->setItem(r,0,item); reportTable->setItem(r,1,new QTableWidgetItem(t.deadline.toString("dd.MM.yyyy HH:mm"))); reportTable->setItem(r,2,new QTableWidgetItem(t.done?"Выполнено":((i==0||g.tasks[i-1].done)?"Текущий этап":"Предстоящий"))); reportTable->setItem(r,3,new QTableWidgetItem("")); }
        }
    }
    void toggleTask(QString goalId, QString taskId, bool checked) {
        Goal *g = findGoal(goalId);
        if (!g) return;
        int taskIndex = -1;
        for (int i = 0; i < g->tasks.size(); ++i) {
            if (g->tasks[i].id == taskId) { taskIndex = i; break; }
        }
        if (taskIndex < 0) return;
        if (checked && taskIndex > 0 && !g->tasks[taskIndex - 1].done) {
            QMessageBox::warning(this, "Порядок этапов", "Сначала завершите предыдущую задачу.");
            refreshTasks();
            return;
        }
        if (!checked) {
            for (int i = taskIndex + 1; i < g->tasks.size(); ++i) {
                if (g->tasks[i].done) {
                    QMessageBox::warning(this, "Порядок этапов", "Нельзя отменить этот этап: один из следующих этапов уже выполнен.");
                    refreshTasks();
                    return;
                }
            }
        }
        g->tasks[taskIndex].done = checked;
        if (!g->tasks.isEmpty() && progress(*g) == 100) {
            if (g->status != "Завершена") {
                g->status = "Завершена";
                QMessageBox::information(this, "Цель достигнута", "Цель достигнута. Отличная работа!");
            }
        } else if (!checked && g->status == "Завершена") {
            g->status = "Активна";
        }
        save();
        refreshAll();
    }
    void addGoal() { GoalDialog d(this); if(d.exec()!=QDialog::Accepted)return; Goal g; g.id=makeId();g.title=d.title->text().trimmed();g.description=d.description->toPlainText();g.deadline=d.deadline->dateTime();g.status=d.status->currentText();goals.append(g);selectedGoalId=g.id;save();refreshAll(); }
    void editGoal() { Goal*g=findGoal(selectedGoalId);if(!g){QMessageBox::information(this,"Цели","Выберите цель.");return;}GoalDialog d(this,g);if(d.exec()!=QDialog::Accepted)return;QDateTime newDeadline=d.deadline->dateTime();for(const auto &task:g->tasks){if(task.deadline>newDeadline){QMessageBox::warning(this,"Срок цели","Срок цели не может быть раньше срока одной из её задач.");return;}}g->title=d.title->text().trimmed();g->description=d.description->toPlainText();g->deadline=newDeadline;g->status=d.status->currentText();save();refreshAll(); }
    void copyGoal() { Goal*g=findGoal(selectedGoalId);if(!g)return;Goal c=*g;c.id=makeId();c.title+=" (копия)";for(auto &t:c.tasks)t.id=makeId();goals.append(c);selectedGoalId=c.id;save();refreshAll(); }
    void deleteGoal() { Goal*g=findGoal(selectedGoalId);if(!g)return;if(QMessageBox::question(this,"Удаление","Удалить цель вместе со всеми задачами?")==QMessageBox::Yes){goals.erase(std::remove_if(goals.begin(),goals.end(),[this](const Goal&x){return x.id==selectedGoalId;}),goals.end());selectedGoalId=goals.isEmpty()?QString():goals.first().id;save();refreshAll();} }
    void addTask() { Goal*g=findGoal(selectedGoalId);if(!g){QMessageBox::information(this,"Задачи","Сначала выберите цель.");return;}TaskDialog d(this);if(d.exec()!=QDialog::Accepted)return;QDateTime previous=g->tasks.isEmpty()?QDateTime():g->tasks.last().deadline;if(d.deadline->dateTime()>g->deadline){QMessageBox::warning(this,"Срок","Срок задачи не может превышать срок цели.");return;}if(previous.isValid()&&d.deadline->dateTime()<=previous){QMessageBox::warning(this,"Последовательность","Срок новой задачи должен быть позже срока предыдущего этапа.");return;}Task t;t.id=makeId();t.title=d.title->text().trimmed();t.description=d.description->toPlainText();t.deadline=d.deadline->dateTime();g->tasks.append(t);if(g->status=="Создана")g->status="Активна";save();refreshAll(); }
    int selectedTaskIndex(Goal *g) { int row=taskTable->currentRow();return g&&row>=0&&row<g->tasks.size()?row:-1; }
    void editTask() {Goal*g=findGoal(selectedGoalId);int i=selectedTaskIndex(g);if(i<0)return;TaskDialog d(this,&g->tasks[i]);if(d.exec()!=QDialog::Accepted)return;QDateTime prev=i?g->tasks[i-1].deadline:QDateTime();QDateTime next=i+1<g->tasks.size()?g->tasks[i+1].deadline:QDateTime();QDateTime dt=d.deadline->dateTime();if(dt>g->deadline||(prev.isValid()&&dt<=prev)||(next.isValid()&&dt>=next)){QMessageBox::warning(this,"Проверка срока","Срок должен быть позже предыдущего этапа, раньше следующего и не позже срока цели.");return;}g->tasks[i].title=d.title->text().trimmed();g->tasks[i].description=d.description->toPlainText();g->tasks[i].deadline=dt;save();refreshAll();}
    void copyTask() {
        Goal *g = findGoal(selectedGoalId);
        int i = selectedTaskIndex(g);
        if (i < 0) return;
        for (int j = i + 1; j < g->tasks.size(); ++j) {
            if (g->tasks[j].done) {
                QMessageBox::warning(this, "Копирование", "Нельзя вставить новый этап перед уже выполненными следующими этапами.");
                return;
            }
        }
        QDateTime nextDeadline = i + 1 < g->tasks.size() ? g->tasks[i + 1].deadline : g->deadline;
        qint64 gapSeconds = g->tasks[i].deadline.secsTo(nextDeadline);
        if (gapSeconds < 2) {
            QMessageBox::warning(this, "Копирование", "Между сроками соседних этапов недостаточно времени для копии.");
            return;
        }
        Task copy = g->tasks[i];
        copy.id = makeId();
        copy.title += " (копия)";
        copy.done = false;
        copy.reminded = false;
        copy.deadline = g->tasks[i].deadline.addSecs(gapSeconds / 2);
        g->tasks.insert(i + 1, copy);
        save();
        refreshAll();
    }
    void deleteTask() {Goal*g=findGoal(selectedGoalId);int i=selectedTaskIndex(g);if(i<0)return;if(QMessageBox::question(this,"Удаление","Удалить выбранную задачу? Все последующие этапы сохранятся.")==QMessageBox::Yes){g->tasks.removeAt(i);save();refreshAll();}}
    void checkReminders() {
        const QDateTime now = QDateTime::currentDateTime();

        for (int goalIndex = 0; goalIndex < goals.size(); ++goalIndex) {
            for (int taskIndex = 0; taskIndex < goals[goalIndex].tasks.size(); ++taskIndex) {
                const Task &task = goals[goalIndex].tasks[taskIndex];
                if (task.done || task.reminded || !task.deadline.isValid()
                    || now < task.deadline.addSecs(-3600)) {
                    continue;
                }

                const QString goalId = goals[goalIndex].id;
                const QString taskId = task.id;
                const QString goalTitle = goals[goalIndex].title;
                const QString taskTitle = task.title;
                goals[goalIndex].tasks[taskIndex].reminded = true;
                save();

                QMessageBox reminder(QMessageBox::Information,
                                     "Напоминание о задаче",
                                     "Скоро срок выполнения задачи:\n" + taskTitle
                                         + "\nЦель: " + goalTitle,
                                     QMessageBox::NoButton, this);
                QPushButton *openButton = reminder.addButton(
                    "Открыть задачу", QMessageBox::AcceptRole);
                QPushButton *rescheduleButton = reminder.addButton(
                    "Перенести срок", QMessageBox::ActionRole);
                QPushButton *completeButton = reminder.addButton(
                    "Выполнено", QMessageBox::ActionRole);
                reminder.addButton("Закрыть", QMessageBox::RejectRole);
                reminder.exec();

                if (reminder.clickedButton() == openButton) {
                    selectedGoalId = goalId;
                    pages->setCurrentWidget(goalsPage);
                    refreshAll();

                    Goal *goal = findGoal(goalId);
                    if (goal) {
                        for (int i = 0; i < goal->tasks.size(); ++i) {
                            if (goal->tasks[i].id == taskId) {
                                taskTable->selectRow(i);
                                editTask();
                                break;
                            }
                        }
                    }
                } else if (reminder.clickedButton() == rescheduleButton) {
                    Goal *goal = findGoal(goalId);
                    if (goal) {
                        int currentIndex = -1;
                        for (int i = 0; i < goal->tasks.size(); ++i) {
                            if (goal->tasks[i].id == taskId) {
                                currentIndex = i;
                                break;
                            }
                        }

                        if (currentIndex >= 0) {
                            QDateTimeEdit dateTimeEdit(
                                goal->tasks[currentIndex].deadline);
                            dateTimeEdit.setCalendarPopup(true);
                            dateTimeEdit.setDisplayFormat("dd.MM.yyyy HH:mm");

                            const QDateTime previousDeadline = currentIndex > 0
                                ? goal->tasks[currentIndex - 1].deadline
                                : QDateTime();
                            const QDateTime nextDeadline = currentIndex + 1 < goal->tasks.size()
                                ? goal->tasks[currentIndex + 1].deadline
                                : goal->deadline;

                            if (previousDeadline.isValid()) {
                                dateTimeEdit.setMinimumDateTime(previousDeadline.addSecs(1));
                            }
                            if (nextDeadline.isValid()) {
                                dateTimeEdit.setMaximumDateTime(nextDeadline.addSecs(-1));
                            }

                            QDialog dialog(this);
                            dialog.setWindowTitle("Перенос срока задачи");
                            auto *dialogLayout = new QVBoxLayout(&dialog);
                            dialogLayout->addWidget(new QLabel("Новый срок выполнения:"));
                            dialogLayout->addWidget(&dateTimeEdit);

                            auto *dialogButtons = new QDialogButtonBox(
                                QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
                            dialogButtons->button(QDialogButtonBox::Ok)->setText("Сохранить");
                            dialogButtons->button(QDialogButtonBox::Cancel)->setText("Отмена");
                            dialogLayout->addWidget(dialogButtons);
                            connect(dialogButtons, &QDialogButtonBox::accepted,
                                    &dialog, &QDialog::accept);
                            connect(dialogButtons, &QDialogButtonBox::rejected,
                                    &dialog, &QDialog::reject);

                            if (dialog.exec() == QDialog::Accepted) {
                                goal->tasks[currentIndex].deadline = dateTimeEdit.dateTime();
                                goal->tasks[currentIndex].reminded = false;
                            }
                        }
                    }
                } else if (reminder.clickedButton() == completeButton) {
                    Goal *goal = findGoal(goalId);
                    if (goal) {
                        int currentIndex = -1;
                        for (int i = 0; i < goal->tasks.size(); ++i) {
                            if (goal->tasks[i].id == taskId) {
                                currentIndex = i;
                                break;
                            }
                        }

                        if (currentIndex >= 0
                            && (currentIndex == 0 || goal->tasks[currentIndex - 1].done)) {
                            goal->tasks[currentIndex].done = true;
                            if (!goal->tasks.isEmpty() && progress(*goal) == 100) {
                                goal->status = "Завершена";
                                QMessageBox::information(
                                    this, "Цель достигнута",
                                    "Цель достигнута. Отличная работа!");
                            }
                        } else {
                            QMessageBox::warning(
                                this, "Порядок этапов",
                                "Сначала завершите предыдущую задачу.");
                        }
                    }
                }

                save();
                refreshAll();
                return;
            }
        }
    }
    void refreshAll() { refreshHome();refreshGoals();if(goalFilter){QString old=goalFilter->currentData().toString();goalFilter->blockSignals(true);goalFilter->clear();goalFilter->addItem("Все активные цели","");for(const auto &g:goals)if(g.status=="Активна")goalFilter->addItem(g.title,g.id);int ix=goalFilter->findData(old);goalFilter->setCurrentIndex(ix<0?0:ix);goalFilter->blockSignals(false);refreshReport();} }
public:
    MainWindow() {
        setWindowTitle("Цель. Код будущего");resize(1180,760);setMinimumSize(900,600);
        dataPath=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/goals.json";QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));load();seedData();
        auto *central=new QWidget;auto *root=new QHBoxLayout(central);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
        auto *sidebar=new QWidget;sidebar->setObjectName("sidebar");sidebar->setFixedWidth(220);auto *sl=new QVBoxLayout(sidebar);sl->setContentsMargins(18,26,18,18);auto *brand=new QLabel("✦  CODE\n      FUTURE");brand->setObjectName("brand");sl->addWidget(brand);sl->addSpacing(25);
        pages=new QStackedWidget;homePage=makeHome();goalsPage=makeGoals();reportPage=makeReport();pages->addWidget(homePage);pages->addWidget(goalsPage);pages->addWidget(reportPage);
        auto addNav=[this,sl](QString text,int index){auto*b=new QPushButton(text);b->setObjectName("navButton");b->setCursor(Qt::PointingHandCursor);sl->addWidget(b);connect(b,&QPushButton::clicked,this,[this,index]{pages->setCurrentIndex(index);refreshAll();});};
        addNav("⌂   Главная",0);addNav("◎   Мои цели",1);addNav("▤   Статистика",2);sl->addStretch();auto *hint=new QLabel("Каждый шаг имеет\nзначение.");hint->setObjectName("sidebarHint");sl->addWidget(hint);
        root->addWidget(sidebar);root->addWidget(pages,1);setCentralWidget(central);
        setStyleSheet("QMainWindow,QWidget{background:#f5f4f8;color:#292638;font-family:'Segoe UI';font-size:10pt;} #sidebar{background:#211d31;} #brand{color:#f5c2df;font-size:17pt;font-weight:800;letter-spacing:2px;} #navButton{background:transparent;color:#d8d2e3;text-align:left;border:0;border-radius:9px;padding:13px;font-weight:600;} #navButton:hover{background:#393149;color:white;} #sidebarHint{color:#aaa2bb;padding:10px;} #pageTitle{font-size:25pt;font-weight:750;color:#292338;} #sectionTitle{font-size:15pt;font-weight:700;} #muted{color:#858092;} #statCard{background:white;border:1px solid #e9e5ef;border-radius:14px;padding:8px;} #statValue{font-size:23pt;font-weight:750;color:#c23d86;} QTableWidget{background:white;border:1px solid #e9e5ef;border-radius:12px;gridline-color:#f0edf3;selection-background-color:#f8d9e9;selection-color:#35283b;} QHeaderView::section{background:#eeeaf3;color:#4b4557;padding:10px;border:0;font-weight:650;} QLineEdit,QTextEdit,QDateTimeEdit,QComboBox{background:white;border:1px solid #dcd6e4;border-radius:7px;padding:7px;} QProgressBar{border:0;background:#eeeaf3;border-radius:6px;text-align:center;height:13px;} QProgressBar::chunk{background:#d9468f;border-radius:6px;} QCheckBox{padding-left:12px;} QSplitter::handle{background:#e8e4ed;width:5px;}");
        refreshAll();connect(&reminderTimer,&QTimer::timeout,this,&MainWindow::checkReminders);reminderTimer.start(30000);
    }
    ~MainWindow(){save();}
};

int main(int argc,char *argv[]) {
    QApplication app(argc,argv); QApplication::setApplicationName("FutureCode"); QApplication::setOrganizationName("FutureCodeSchool");
    MainWindow window;window.show();return app.exec();
}
