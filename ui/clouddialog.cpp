/*
#    FVD++, an advanced coaster design tool for NoLimits
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "clouddialog.h"
#include "cloudclient.h"
#include "mainwindow.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
enum Page { ServerPage, SignInPage, ProjectsPage };

QLabel* heading(const QString& text, QWidget* parent)
{
    QLabel* label = new QLabel(text, parent);
    label->setProperty("role", "title");
    return label;
}

QLabel* caption(const QString& text, QWidget* parent)
{
    QLabel* label = new QLabel(text, parent);
    label->setProperty("role", "caption");
    label->setWordWrap(true);
    return label;
}
}

CloudDialog::CloudDialog(MainWindow* window) : QDialog(window), mainWindow(window)
{
    setWindowTitle(tr("Cloud Projects"));
    setObjectName("cloudDialog");
    resize(520, 420);
    CloudClient* cloud = CloudClient::instance();

    pages = new QStackedWidget(this);
    status = new QLabel(this);
    status->setWordWrap(true);

    // Server
    QWidget* server = new QWidget(pages);
    urlEdit = new QLineEdit(server);
    urlEdit->setPlaceholderText("https://<project>.supabase.co");
    keyEdit = new QLineEdit(server);
    keyEdit->setPlaceholderText(tr("anon public key"));
    QPushButton* saveServerButton = new QPushButton(tr("Save"), server);
    saveServerButton->setDefault(true);
    QFormLayout* serverForm = new QFormLayout;
    serverForm->addRow(tr("Project URL"), urlEdit);
    serverForm->addRow(tr("API key"), keyEdit);
    QVBoxLayout* serverLayout = new QVBoxLayout(server);
    serverLayout->setContentsMargins(0, 0, 0, 0);
    serverLayout->addWidget(heading(tr("Cloud server"), server));
    serverLayout->addWidget(caption(tr("The Supabase project that stores everyone's accounts and projects. "
                                       "Its URL and anon public key are under Project Settings > API."), server));
    serverLayout->addLayout(serverForm);
    serverLayout->addStretch();
    QHBoxLayout* serverButtons = new QHBoxLayout;
    serverButtons->addStretch();
    serverButtons->addWidget(saveServerButton);
    serverLayout->addLayout(serverButtons);
    connect(saveServerButton, &QPushButton::clicked, this, &CloudDialog::saveServer);
    pages->addWidget(server);

    // Sign in
    QWidget* signInPage = new QWidget(pages);
    emailEdit = new QLineEdit(signInPage);
    emailEdit->setPlaceholderText("you@example.com");
    passwordEdit = new QLineEdit(signInPage);
    passwordEdit->setEchoMode(QLineEdit::Password);
    signInButton = new QPushButton(tr("Sign in"), signInPage);
    signInButton->setDefault(true);
    signUpButton = new QPushButton(tr("Create account"), signInPage);
    QPushButton* serverButton = new QPushButton(tr("Server..."), signInPage);
    QFormLayout* signInForm = new QFormLayout;
    signInForm->addRow(tr("Email"), emailEdit);
    signInForm->addRow(tr("Password"), passwordEdit);
    QVBoxLayout* signInLayout = new QVBoxLayout(signInPage);
    signInLayout->setContentsMargins(0, 0, 0, 0);
    signInLayout->addWidget(heading(tr("Sign in"), signInPage));
    signInLayout->addWidget(caption(tr("Sign in to keep your projects online and open them on any computer."), signInPage));
    signInLayout->addLayout(signInForm);
    signInLayout->addStretch();
    QHBoxLayout* signInButtons = new QHBoxLayout;
    signInButtons->addWidget(serverButton);
    signInButtons->addStretch();
    signInButtons->addWidget(signUpButton);
    signInButtons->addWidget(signInButton);
    signInLayout->addLayout(signInButtons);
    connect(signInButton, &QPushButton::clicked, this, [this]() { signIn(false); });
    connect(signUpButton, &QPushButton::clicked, this, [this]() { signIn(true); });
    connect(passwordEdit, &QLineEdit::returnPressed, this, [this]() { signIn(false); });
    connect(serverButton, &QPushButton::clicked, this, [this]() {
        status->clear();
        pages->setCurrentIndex(ServerPage);
    });
    pages->addWidget(signInPage);

    // Projects
    QWidget* projects = new QWidget(pages);
    accountLabel = caption(QString(), projects);
    QPushButton* signOutButton = new QPushButton(tr("Sign out"), projects);
    QPushButton* refreshButton = new QPushButton(tr("Refresh"), projects);
    list = new QTreeWidget(projects);
    list->setHeaderLabels({ tr("Name"), tr("Modified"), tr("Size") });
    list->setRootIsDecorated(false);
    list->setUniformRowHeights(true);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    openButton = new QPushButton(tr("Open"), projects);
    openButton->setDefault(true);
    uploadButton = new QPushButton(tr("Save current project..."), projects);
    deleteButton = new QPushButton(tr("Delete"), projects);
    QHBoxLayout* top = new QHBoxLayout;
    top->addWidget(accountLabel, 1);
    top->addWidget(refreshButton);
    top->addWidget(signOutButton);
    QHBoxLayout* bottom = new QHBoxLayout;
    bottom->addWidget(deleteButton);
    bottom->addStretch();
    bottom->addWidget(uploadButton);
    bottom->addWidget(openButton);
    QVBoxLayout* projectsLayout = new QVBoxLayout(projects);
    projectsLayout->setContentsMargins(0, 0, 0, 0);
    projectsLayout->addLayout(top);
    projectsLayout->addWidget(list, 1);
    projectsLayout->addLayout(bottom);
    connect(signOutButton, &QPushButton::clicked, this, [cloud]() { cloud->signOut(); });
    connect(refreshButton, &QPushButton::clicked, this, &CloudDialog::refresh);
    connect(openButton, &QPushButton::clicked, this, &CloudDialog::openSelected);
    connect(uploadButton, &QPushButton::clicked, this, &CloudDialog::uploadCurrent);
    connect(deleteButton, &QPushButton::clicked, this, &CloudDialog::deleteSelected);
    connect(list, &QTreeWidget::itemDoubleClicked, this, &CloudDialog::openSelected);
    connect(list, &QTreeWidget::itemSelectionChanged, this, [this]() {
        const bool any = !selectedName().isEmpty();
        openButton->setEnabled(any);
        deleteButton->setEnabled(any);
    });
    pages->addWidget(projects);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(pages, 1);
    layout->addWidget(status);

    connect(cloud, &CloudClient::sessionChanged, this, [this]() { if(isVisible()) showPage(); });
}

void CloudDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    showPage();
}

void CloudDialog::showPage()
{
    CloudClient* cloud = CloudClient::instance();
    status->clear();
    urlEdit->setText(cloud->serverUrl());
    keyEdit->setText(cloud->apiKey());
    if(!cloud->isConfigured()) {
        pages->setCurrentIndex(ServerPage);
    } else if(!cloud->isSignedIn()) {
        passwordEdit->clear();
        pages->setCurrentIndex(SignInPage);
        (emailEdit->text().isEmpty() ? emailEdit : passwordEdit)->setFocus();
    } else {
        accountLabel->setText(tr("Signed in as %1").arg(cloud->email()));
        pages->setCurrentIndex(ProjectsPage);
        refresh();
    }
}

void CloudDialog::setBusy(bool busy, const QString& text)
{
    pages->setEnabled(!busy);
    status->setForegroundRole(QPalette::WindowText);
    status->setText(text);
    if(busy) setCursor(Qt::BusyCursor);
    else unsetCursor();
}

void CloudDialog::showError(const QString& text)
{
    setBusy(false);
    status->setText(text);
    status->setForegroundRole(QPalette::BrightText);
}

QString CloudDialog::selectedName() const
{
    const QList<QTreeWidgetItem*> items = list->selectedItems();
    return items.isEmpty() ? QString() : items.first()->data(0, Qt::UserRole).toString();
}

void CloudDialog::saveServer()
{
    const QString url = urlEdit->text().trimmed();
    if(!url.startsWith("https://") || keyEdit->text().trimmed().isEmpty()) {
        showError(tr("Enter the project URL (starting with https://) and its API key."));
        return;
    }
    CloudClient::instance()->setServer(url, keyEdit->text());
    showPage();
}

void CloudDialog::signIn(bool createAccount)
{
    const QString email = emailEdit->text().trimmed();
    if(!email.contains('@') || passwordEdit->text().isEmpty()) {
        showError(tr("Enter your email address and password."));
        return;
    }
    if(createAccount && passwordEdit->text().size() < 8) {
        showError(tr("Choose a password of at least 8 characters."));
        return;
    }
    setBusy(true, createAccount ? tr("Creating account...") : tr("Signing in..."));
    QPointer<CloudDialog> self(this);
    auto done = [self](bool ok, const QString& message) {
        if(!self) return;
        if(!ok) { self->showError(message); return; }
        self->setBusy(false, message);
        self->passwordEdit->clear();
    };
    if(createAccount) CloudClient::instance()->signUp(email, passwordEdit->text(), done);
    else CloudClient::instance()->signIn(email, passwordEdit->text(), done);
}

void CloudDialog::refresh()
{
    setBusy(true, tr("Loading projects..."));
    QPointer<CloudDialog> self(this);
    CloudClient::instance()->listProjects([self](bool ok, const QString& error,
                                                 const QList<CloudClient::Project>& projects) {
        if(!self) return;
        if(!ok) { self->showError(error); return; }
        const QString previous = self->selectedName();
        self->list->clear();
        const QLocale locale;
        for(const CloudClient::Project& p : projects) {
            QTreeWidgetItem* item = new QTreeWidgetItem(self->list);
            item->setText(0, p.name);
            item->setData(0, Qt::UserRole, p.name);
            item->setText(1, locale.toString(p.modified, QLocale::ShortFormat));
            item->setText(2, locale.formattedDataSize(p.size));
            if(p.name == previous) item->setSelected(true);
        }
        self->openButton->setEnabled(!self->selectedName().isEmpty());
        self->deleteButton->setEnabled(!self->selectedName().isEmpty());
        self->setBusy(false, projects.isEmpty() ? tr("No projects yet. Save the current project to add one.")
                                                : QString());
    });
}

void CloudDialog::openSelected()
{
    const QString name = selectedName();
    if(name.isEmpty()) return;
    setBusy(true, tr("Downloading %1...").arg(name));
    QPointer<CloudDialog> self(this);
    CloudClient::instance()->download(name, [self, name](bool ok, const QString& error, const QByteArray& data) {
        if(!self) return;
        if(!ok) { self->showError(error); return; }
        self->setBusy(false);
        if(self->mainWindow->openCloudProject(name, data)) self->accept();
    });
}

void CloudDialog::uploadCurrent()
{
    QPointer<CloudDialog> self(this);
    mainWindow->saveToCloud([self](bool) { if(self) self->refresh(); });
}

void CloudDialog::deleteSelected()
{
    const QString name = selectedName();
    if(name.isEmpty()) return;
    if(QMessageBox::question(this, tr("Delete Cloud Project"),
                             tr("Delete \"%1\" from the cloud? This cannot be undone.").arg(name))
       != QMessageBox::Yes) return;
    setBusy(true, tr("Deleting %1...").arg(name));
    QPointer<CloudDialog> self(this);
    CloudClient::instance()->remove(name, [self](bool ok, const QString& error) {
        if(!self) return;
        if(!ok) { self->showError(error); return; }
        self->refresh();
    });
}
