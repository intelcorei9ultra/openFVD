/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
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

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QVector>

#include "mnode.h"
#include "exportui.h"
#include "optionsmenu.h"
#include "conversionpanel.h"
#include "graphwidget.h"
#include <sstream>
#include "trackwidget.h"
#include <QTimer>
#include "undohandler.h"
#include "undoaction.h"
#include <QMessageBox>
#include <QFileDialog>
#include <QCloseEvent>
#include "objectexporter.h"
#include "icons.h"
#include <QActionGroup>
#include <QComboBox>
#include <QLabel>
#include <QTabBar>
#include <QToolButton>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QPushButton>
#include <QStandardPaths>
#include <QInputDialog>
#include <QLineEdit>
#include <QPointer>
#include "cloudclient.h"
#include "clouddialog.h"

MainWindow* gloParent;
bool MainWindow::quietMode = false;
glViewWidget* glView;

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    gloParent = this;
    project = NULL;

    // load options
    mOptions = new optionsMenu(this);
    mOptions->setWindowFlags(mOptions->windowFlags() | Qt::CustomizeWindowHint);
    mOptions->setWindowFlags(mOptions->windowFlags() & (~Qt::WindowMinimizeButtonHint));
    mOptions->setWindowFlags(mOptions->windowFlags() & (~Qt::WindowContextHelpButtonHint));

#ifdef Q_OS_MAC
    mOptions->setWindowModality(Qt::WindowModal);
    mOptions->setWindowFlags((windowFlags() & ~Qt::WindowType_Mask) | Qt::Sheet);
#endif

    ui->setupUi(this);

    glView = new glViewWidget(ui->mainFrame);
    glView->setObjectName(QStringLiteral("GraphicsView"));
    glView->setMinimumSize(QSize(200, 140));
    glView->setMouseTracking(true);
    glView->setFocusPolicy(Qt::StrongFocus);
    ui->viewLayout->insertWidget(0, glView, 1);
    ui->splitter->setStretchFactor(0, 0);
    ui->splitter->setStretchFactor(1, 1);
    ui->vertSplitter->setStretchFactor(0, 1);
    graphHeight = 320;
    setupToolBar();
    setupCloud();

    // set up all sub widgets etc
    project = ui->projectTab;
    currentFileName.clear();
    this->setWindowTitle(QString("FVD++ - unsaved Work"));


    phantomChanges = false;

    // init conversion panel
    mConversion = new conversionPanel(this);
    mConversion->setWindowFlags(mConversion->windowFlags() | Qt::CustomizeWindowHint);
    mConversion->setWindowFlags(mConversion->windowFlags() & (~Qt::WindowMinimizeButtonHint));
    mConversion->setWindowFlags(mConversion->windowFlags() & (~Qt::WindowContextHelpButtonHint));

    //ui->customPlot->hide();
    mGraphWidget = NULL;

    delete ui->customPlot;
    ui->customPlot = NULL;


    exportScreen = new exportUi(this, ui->projectTab);
    exportScreen->setWindowFlags(exportScreen->windowFlags() | Qt::CustomizeWindowHint);
    exportScreen->setWindowFlags(exportScreen->windowFlags() & (~Qt::WindowMinimizeButtonHint));
    exportScreen->setWindowFlags(exportScreen->windowFlags() & (~Qt::WindowContextHelpButtonHint));

    mObjectExporter = new objectExporter(this);
    mObjectExporter->setWindowFlags(exportScreen->windowFlags());

    setUndoButtons();
    undoChanges = false;

    QTabBar *tabBar = ui->tabChooser->findChild<QTabBar*>();
    // the project tab cannot be closed
    const int closeSide = tabBar->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, NULL, tabBar);
    tabBar->setTabButton(0, QTabBar::ButtonPosition(closeSide), NULL);

    selectedFunc = NULL;


    QTimer *timer = new QTimer(this);
    connect(timer, SIGNAL(timeout()), glView, SLOT(update()));
    connect(timer, SIGNAL(timeout()), this, SLOT(showCurInfoPanel()));
	timer->start(10);

    // Work without a file name is autosaved to a per-instance file; the lock
    // tells later instances whether that file belongs to a running FVD++.
    QDir().mkpath(autosaveDir());
    const QString autosaveBase = autosaveDir() + QString("/untitled-%1").arg(QCoreApplication::applicationPid());
    untitledAutosavePath = autosaveBase + ".fvd";
    autosaveLock = new QLockFile(autosaveBase + ".lock");
    autosaveLock->tryLock(0);

    QTimer *autosave = new QTimer(this);
    connect(autosave, SIGNAL(timeout()), this, SLOT(doAutoSave()));
    if(!quietMode) autosave->start(1000*60);

    connect(this, SIGNAL(emitMessage(QString,int)), ui->statusBar, SLOT(showMessage(QString,int)));

    // The OpenGL view used to do this from initializeGL(). The Vulkan view
    // initializes lazily on its first frame (and not at all without Vulkan),
    // so set up the project here.
    initProject();
    markSaved();

    // After main() has opened a file from the command line.
    if(!quietMode) QTimer::singleShot(0, this, SLOT(offerRecovery()));
}

/* ---------------------------------------------------------------------------
 *  Menus and tool bar
 * ------------------------------------------------------------------------ */

QList<QAction*> MainWindow::shaderActions() const
{
    return { ui->actionUseShader0, ui->actionUseShader1, ui->actionUseShader2,
             ui->actionUseShader3, ui->actionUseShader4, ui->actionUseShader5 };
}

void MainWindow::setupToolBar()
{
    ui->actionNew->setIcon(Icons::get(Icons::New));
    ui->actionLoad->setIcon(Icons::get(Icons::Open));
    ui->actionSave->setIcon(Icons::get(Icons::Save));
    ui->actionSave_As->setIcon(Icons::get(Icons::SaveAs));
    ui->actionExport->setIcon(Icons::get(Icons::Export));
    ui->actionExport_Model_As->setIcon(Icons::get(Icons::Model));
    ui->actionQuit->setIcon(Icons::get(Icons::Quit));
    ui->actionUndo->setIcon(Icons::get(Icons::Undo));
    ui->actionRedo->setIcon(Icons::get(Icons::Redo));
    ui->actionOptions->setIcon(Icons::get(Icons::Options));
    ui->actionConversion_Panel->setIcon(Icons::get(Icons::Convert));
    ui->actionLoad->setShortcuts({ QKeySequence("Ctrl+L"), QKeySequence("Ctrl+O") });

    // What the track color shows, in the menu (Ctrl+1 to Ctrl+6) and the tool bar.
    QActionGroup* group = new QActionGroup(this);
    shaderBox = new QComboBox(ui->mainToolBar);
    shaderBox->setFocusPolicy(Qt::NoFocus);
    shaderBox->setToolTip(tr("Color the track by a value along it (Ctrl+1 to Ctrl+6)"));
    for(QAction* action : shaderActions()) {
        group->addAction(action);
        shaderBox->addItem(action->text());
    }
    connect(shaderBox, &QComboBox::activated, this, [this](int index) { shaderActions().at(index)->trigger(); });

    QWidget* filler = new QWidget(ui->mainToolBar);
    filler->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    QLabel* shaderLabel = new QLabel(tr("Color track by"), ui->mainToolBar);
    shaderLabel->setProperty("role", "caption");
    shaderLabel->setContentsMargins(8, 0, 6, 0);
    ui->mainToolBar->addSeparator();
    ui->mainToolBar->addWidget(shaderLabel);
    ui->mainToolBar->addWidget(shaderBox);
    ui->mainToolBar->addWidget(filler);
    ui->mainToolBar->addAction(ui->actionConversion_Panel);
    ui->mainToolBar->addAction(ui->actionOptions);

    for(QAction* action : ui->mainToolBar->actions()) {
        QToolButton* button = qobject_cast<QToolButton*>(ui->mainToolBar->widgetForAction(action));
        if(!button) continue;
        button->setFocusPolicy(Qt::NoFocus);
        const QString name = action->text().remove(QChar(0x2026));
        const QString keys = action->shortcut().toString(QKeySequence::NativeText);
        action->setToolTip(keys.isEmpty() ? name : name + " (" + keys + ")");
        if(action == ui->actionExport) button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }

    QLabel* hint = new QLabel(tr("3D view: right-click to fly, WASD to move, Space for POV, F for full screen"), this);
    hint->setProperty("role", "caption");
    hint->setContentsMargins(0, 0, 12, 0);
    ui->statusBar->addPermanentWidget(hint);
    ui->statusBar->setSizeGripEnabled(false);
}

/* ---------------------------------------------------------------------------
 *  Unsaved work
 * ------------------------------------------------------------------------ */

QString MainWindow::autosaveDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/autosave";
}

void MainWindow::updateTitle()
{
    setWindowTitle(currentFileName.isEmpty() ? QString("FVD++ - unsaved Work") : QString("FVD++ - " + currentFileName));
}

bool MainWindow::writeProjectTo(const QString& fileName, QString* message)
{
    // Write next to the target first, so a failed save never destroys the
    // previous file.
    const QString temp = fileName + ".saving";
    saver gott(temp, ui->projectTab, this);
    const QString output = gott.doSave();
    if(message) *message = output;
    if(output.startsWith("Error") || !QFile::exists(temp)) {
        QFile::remove(temp);
        return false;
    }
    QFile::remove(fileName);
    if(!QFile::rename(temp, fileName)) {
        if(message) *message = QString("Error: could not write ") + fileName;
        return false;
    }
    return true;
}

// Hash of the project as it would be saved. Comparing it is how FVD++ knows
// whether there is unsaved work, whatever was edited.
QByteArray MainWindow::projectFingerprint()
{
    const QString temp = autosaveDir() + QString("/state-%1.tmp").arg(QCoreApplication::applicationPid());
    {
        saver gott(temp, ui->projectTab, this);
        gott.doSave();
    }
    QFile file(temp);
    QByteArray hash;
    if(file.open(QIODevice::ReadOnly)) {
        hash = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1);
        file.close();
    }
    file.remove();
    return hash;
}

bool MainWindow::isModified()
{
    return projectFingerprint() != savedFingerprint;
}

void MainWindow::markSaved()
{
    savedFingerprint = projectFingerprint();
    autosavedFingerprint = savedFingerprint;
    removeUntitledAutosave();
    updateTitle();
}

void MainWindow::removeUntitledAutosave()
{
    QFile::remove(untitledAutosavePath);
}

void MainWindow::doAutoSave()
{
    const QByteArray current = projectFingerprint();
    if(current == autosavedFingerprint) return;
    autosavedFingerprint = current;

    if(current == savedFingerprint) {   // back to the saved state
        removeUntitledAutosave();
        return;
    }
    if(currentFileName.isEmpty()) {
        if(writeProjectTo(untitledAutosavePath)) {
            showMessage(QString("Autosaved unsaved work to ").append(QDir::toNativeSeparators(untitledAutosavePath)));
        }
    } else {
        backupSave();
    }
}

// Before the project is closed or replaced. Work with a file name is saved
// to it; new work asks. Returns false if the user cancelled.
bool MainWindow::maybeSave()
{
    if(!isModified()) {
        return true;
    }

    if(!currentFileName.isEmpty()) {
        QString output;
        if(writeProjectTo(currentFileName, &output)) {
            markSaved();
            return true;
        }
        QMessageBox mb(this);
        mb.setIcon(QMessageBox::Warning);
        mb.setWindowTitle(tr("Application"));
        mb.setText(tr("Your changes could not be saved to %1.").arg(QDir::toNativeSeparators(currentFileName)));
        mb.setInformativeText(output);
        QPushButton* saveAs = mb.addButton(tr("Save As..."), QMessageBox::AcceptRole);
        mb.addButton(tr("Don't Save"), QMessageBox::DestructiveRole);
        QPushButton* cancel = mb.addButton(QMessageBox::Cancel);
        mb.setDefaultButton(saveAs);
        mb.exec();
        if(mb.clickedButton() == cancel) return false;
        if(mb.clickedButton() == saveAs) {
            on_actionSave_As_triggered();
            return !isModified();
        }
        return true;
    }

    QMessageBox mb(this);
    mb.setIcon(QMessageBox::Warning);
    mb.setWindowTitle(tr("Application"));
    mb.setText(tr("Your work has not been saved yet."));
    mb.setInformativeText(tr("Do you want to save it?"));
    mb.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    mb.setDefaultButton(QMessageBox::Save);
    const int ret = mb.exec();
    if(ret == QMessageBox::Cancel) return false;
    if(ret == QMessageBox::Save) {
        on_actionSave_As_triggered();
        return !currentFileName.isEmpty() && !isModified();
    }
    return true;
}

// Untitled work left behind by an FVD++ that did not close normally.
void MainWindow::offerRecovery()
{
    QFileInfoList candidates = QDir(autosaveDir()).entryInfoList({ "untitled-*.fvd" }, QDir::Files, QDir::Time);
    for(const QFileInfo& info : candidates) {
        if(info.absoluteFilePath() == QFileInfo(untitledAutosavePath).absoluteFilePath()) continue;

        // Only take files whose instance is gone (its lock is free or stale).
        QLockFile lock(info.absolutePath() + "/" + info.completeBaseName() + ".lock");
        lock.setStaleLockTime(0);
        if(!lock.tryLock(0)) continue;

        QMessageBox mb(this);
        mb.setIcon(QMessageBox::Question);
        mb.setWindowTitle(tr("Recover unsaved work"));
        mb.setText(tr("FVD++ found unsaved work from %1 that was not closed normally.")
                   .arg(QLocale().toString(info.lastModified(), QLocale::ShortFormat)));
        mb.setInformativeText(tr("Do you want to restore it?"));
        QPushButton* restore = mb.addButton(tr("Restore"), QMessageBox::AcceptRole);
        QPushButton* discard = mb.addButton(tr("Discard"), QMessageBox::DestructiveRole);
        mb.addButton(tr("Later"), QMessageBox::RejectRole);
        mb.setDefaultButton(restore);
        mb.exec();

        if(mb.clickedButton() == restore) {
            if(!maybeSave()) {
                lock.unlock();
                return;
            }
            saver gott(info.absoluteFilePath(), ui->projectTab, this);
            const QString output = gott.doLoad();
            glView->paintMode = true;
            if(output.contains("Error:")) {
                showMessage(QString("Could not restore: ").append(output));
                currentFileName.clear();
                ui->projectTab->init();
                markSaved();
            } else {
                currentFileName.clear();
                markSaved();
                // Still unsaved: keep it protected by this instance's autosave.
                savedFingerprint.clear();
                autosavedFingerprint.clear();
                QFile::remove(untitledAutosavePath);
                QFile::rename(info.absoluteFilePath(), untitledAutosavePath);
                updateTitle();
                showMessage("Restored unsaved work. Use Save As to keep it.");
            }
        } else if(mb.clickedButton() == discard) {
            QFile::remove(info.absoluteFilePath());
        } else {
            lock.unlock();
            continue;   // keep it for next time
        }
        lock.unlock();  // also removes the lock file
        return;         // one at a time
    }
}

MainWindow::~MainWindow()
{
    delete autosaveLock;
    delete ui;
    exit(0);
}

void MainWindow::initProject()
{
    ui->projectTab->init();
}


track* MainWindow::curTrack()
{
    if(ui->tabChooser->currentIndex() == 0) {
        return NULL;
    } else {
        trackWidget* curWidget = (trackWidget*)ui->tabChooser->currentWidget();
        return curWidget->inTrack->trackData;
    }
}

QList<trackHandler*> MainWindow::getTrackList()
{
    return ui->projectTab->trackList;
}

void MainWindow::on_actionExportAs_triggered()
{
    exportScreen->updateBoxes();
    exportScreen->show();
}

void MainWindow::on_actionNew_triggered()
{
    if(!maybeSave()) return;
    currentFileName.clear();
    ui->projectTab->init();
    markSaved();
}

void MainWindow::addProject(QString fileName) {
    ui->projectTab->importFromProject(fileName);
}

void MainWindow::loadProject(QString fileName)
{
    currentFileName.clear();

    saver* gott = new saver(fileName, ui->projectTab, this);
    QString output = gott->doLoad();

    if(output.contains("Warning:") || output.contains("Error:")) {
        QMessageBox mb(this);
        mb.setWindowTitle(tr("Application"));
        mb.setText(output);
        mb.setIcon(QMessageBox::Warning);
        mb.setDefaultButton(QMessageBox::Ok);
        mb.exec();

        if(output.contains("Warning:")) currentFileName = fileName;
        else if(output.contains("Error:")) { currentFileName.clear(); ui->projectTab->init(); }
    } else {
        ui->statusBar->showMessage(output, 5000);
        currentFileName = fileName;
    }

    glView->paintMode = true;

    delete gott;
    markSaved();
}

#ifdef Q_OS_MAC
void MainWindow::on_actionLoad_triggered(QString fileName)
{
#endif
#ifndef Q_OS_MAC
void MainWindow::on_actionLoad_triggered()
{
    QString fileName;
#endif
    if(!maybeSave()) return;
    glView->paintMode = false;
    fileName = QFileDialog::getOpenFileName(this, "open FVD Data", "", "FVD Data(*.fvd);;Backed Up FVD Data(*.bak)");

    if(fileName.isEmpty()) {
        glView->paintMode = true;
        return;
    }

    currentFileName.clear();

    saver* gott = new saver(fileName, ui->projectTab, this);
    QString output = gott->doLoad();

    if(output.contains("Warning:") || output.contains("Error:")) {
        QMessageBox mb(this);
        mb.setWindowTitle(tr("Application"));
        mb.setText(output);
        mb.setIcon(QMessageBox::Warning);
        mb.setDefaultButton(QMessageBox::Ok);
        mb.exec();

        if(output.contains("Warning:")) currentFileName = fileName;
        else if(output.contains("Error:")) { currentFileName.clear(); ui->projectTab->init(); }
    } else {
        ui->statusBar->showMessage(output, 5000);
        currentFileName = fileName;
    }

    glView->paintMode = true;

    delete gott;
    markSaved();
}

void MainWindow::on_actionSave_triggered()
{
    if(glView->moveMode) {
        glView->cameraMov.z = 1.f;
        return;
    }

    if(currentFileName.isEmpty()) {
        on_actionSave_As_triggered();
        return;
    }
    QString output;
    if(writeProjectTo(currentFileName, &output)) {
        markSaved();
        // A cloud project is saved to its local copy, then uploaded.
        if(!CloudClient::instance()->projectNameFor(currentFileName).isEmpty()) {
            uploadCloudCopy();
            return;
        }
    }
    ui->statusBar->showMessage(output, 5000);
}

/* ---------------------------------------------------------------------------
 *  Cloud projects
 * ------------------------------------------------------------------------ */

void MainWindow::setupCloud()
{
    QAction* browse = new QAction(tr("Cloud Projects..."), this);
    browse->setShortcut(QKeySequence("Ctrl+Shift+O"));
    QAction* save = new QAction(tr("Save to Cloud..."), this);
    save->setShortcut(QKeySequence("Ctrl+Alt+S"));
    ui->menuFile->insertActions(ui->actionExport, { browse, save });
    ui->menuFile->insertSeparator(ui->actionExport);
    connect(browse, &QAction::triggered, this, [this]() {
        if(!cloudDialog) cloudDialog = new CloudDialog(this);
        cloudDialog->show();
        cloudDialog->raise();
        cloudDialog->activateWindow();
    });
    connect(save, &QAction::triggered, this, [this]() { saveToCloud(); });
}

bool MainWindow::openCloudProject(const QString& name, const QByteArray& data)
{
    if(!maybeSave()) return false;
    const QString path = CloudClient::instance()->cachePath(name);
    QFile file(path + ".download");
    if(!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        file.close();
        file.remove();
        QMessageBox::warning(this, tr("Cloud Projects"), tr("Could not write %1.").arg(path));
        return false;
    }
    file.close();
    QFile::remove(path);
    if(!file.rename(path)) {
        file.remove();
        QMessageBox::warning(this, tr("Cloud Projects"), tr("Could not write %1.").arg(path));
        return false;
    }
    loadProject(path);
    return true;
}

void MainWindow::saveToCloud(std::function<void(bool ok)> done)
{
    CloudClient* cloud = CloudClient::instance();
    if(!cloud->isSignedIn()) {
        QMessageBox::information(this, tr("Save to Cloud"),
                                 tr("Sign in under File > Cloud Projects first."));
        if(done) done(false);
        return;
    }
    QString name = cloud->projectNameFor(currentFileName);
    if(name.isEmpty()) {
        name = currentFileName.isEmpty() ? tr("Untitled") : QFileInfo(currentFileName).completeBaseName();
    }
    bool ok = false;
    name = CloudClient::cleanName(QInputDialog::getText(this, tr("Save to Cloud"), tr("Project name"),
                                                        QLineEdit::Normal, name, &ok));
    if(!ok || name.isEmpty()) {
        if(done) done(false);
        return;
    }
    const QString path = cloud->cachePath(name);
    if(path != currentFileName && QFile::exists(path)
       && QMessageBox::question(this, tr("Save to Cloud"),
                                tr("A cloud project named \"%1\" already exists. Replace it?").arg(name))
          != QMessageBox::Yes) {
        if(done) done(false);
        return;
    }
    QString output;
    if(!writeProjectTo(path, &output)) {
        showMessage(output);
        if(done) done(false);
        return;
    }
    currentFileName = path;
    markSaved();
    uploadCloudCopy(done);
}

void MainWindow::uploadCloudCopy(std::function<void(bool ok)> done)
{
    CloudClient* cloud = CloudClient::instance();
    const QString name = cloud->projectNameFor(currentFileName);
    QFile file(currentFileName);
    if(name.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        if(done) done(false);
        return;
    }
    const QByteArray data = file.readAll();
    showMessage(tr("Uploading %1 to the cloud...").arg(name), 0);
    QPointer<MainWindow> self(this);
    cloud->upload(name, data, [self, name, done](bool ok, const QString& error) {
        if(self) {
            if(ok) self->showMessage(tr("Saved %1 to the cloud").arg(name));
            else self->showMessage(tr("Saved locally, but the upload failed: %1").arg(error), 0);
        }
        if(done) done(ok);
    });
}

void MainWindow::backupSave()
{
    if(currentFileName.isEmpty()) {
        return;
    }
    if(writeProjectTo(QString().append(currentFileName).append(".bak"))) {
        showMessage(QString("Executed autosave to ").append(currentFileName).append(".bak"));
    }
}

void MainWindow::on_actionSave_As_triggered()
{
    if(glView->moveMode) {
        return;
    }
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save File"), "", tr("FVD Data (*.fvd)"));

    if(!fileName.endsWith(".fvd") && !fileName.isEmpty()) {
        fileName.append(".fvd");
    }
    if(fileName.isEmpty()) {
        return;
    }
    QString output;
    if(writeProjectTo(fileName, &output)) {
        currentFileName = fileName;
        markSaved();
    }
    showMessage(output);
}

void MainWindow::on_actionQuit_triggered()
{
    this->close();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if(maybeSave()) {
        // Saved or deliberately discarded: no recovery needed next time.
        removeUntitledAutosave();
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::on_actionUndo_triggered()
{
    trackWidget* mWidget;
    if(ui->tabChooser->currentIndex() == 0) {
        if(ui->projectTab->selTrack) {
            mWidget = ui->projectTab->selTrack->trackWidgetItem;
        } else {
            ui->actionRedo->setEnabled(false);
            ui->actionUndo->setEnabled(false);
            return;
        }
    } else {
        mWidget = (trackWidget*)ui->tabChooser->currentWidget();
    }
    mWidget->inTrack->mUndoHandler->doUndo();
    setUndoButtons();
}

void MainWindow::on_actionRedo_triggered()
{
    trackWidget* mWidget;
    if(ui->tabChooser->currentIndex() == 0) {
        if(ui->projectTab->selTrack) {
            mWidget = ui->projectTab->selTrack->trackWidgetItem;
        } else {
            ui->actionRedo->setEnabled(false);
            ui->actionUndo->setEnabled(false);
            return;
        }
    } else {
        mWidget = (trackWidget*)ui->tabChooser->currentWidget();
    }
    mWidget->inTrack->mUndoHandler->doRedo();
    setUndoButtons();
}

void MainWindow::on_actionUseShader0_triggered()
{
    useShader(0);
}

void MainWindow::on_actionUseShader1_triggered()
{
    useShader(1);
}

void MainWindow::on_actionUseShader2_triggered()
{
    useShader(2);
}

void MainWindow::on_actionUseShader3_triggered()
{
    useShader(3);
}

void MainWindow::on_actionUseShader4_triggered()
{
    useShader(4);
}

void MainWindow::on_actionUseShader5_triggered()
{
    useShader(5);
}

void MainWindow::useShader(int shader)
{
    glView->curTrackShader = shader;
    glView->hasChanged = true;
    shaderActions().at(shader)->setChecked(true);   // unchecks the others
    shaderBox->setCurrentIndex(shader);
}

void MainWindow::showCurInfoPanel()
{
    if(!glView->povMode || curTrack() == NULL) {
        return;
    }
    // glView->update() only schedules a frame, so glView->povNode may not be
    // set yet (or may be stale after an edit); look the node up directly.
    mnode* node = curTrack()->getPoint(glView->povPos);
    if(node == NULL) {
        return;
    }
    updateInfoPanel(node);
}

void MainWindow::updateInfoPanel()
{
    if(curTrack() == NULL) {
        return;
    }

    trackWidget* temp = (trackWidget*)ui->tabChooser->currentWidget();
    temp->updateSectionFrame();
    mnode* lastnode;
    if(curTrack()->lSections.size() != 0 && curTrack()->activeSection != NULL) {
		lastnode = &curTrack()->activeSection->lNodes[curTrack()->activeSection->lNodes.size()-1];
	} else {
        lastnode = curTrack()->anchorNode;
    }
    updateInfoPanel(lastnode);
}

void MainWindow::updateInfoPanel(mnode* lastnode)
{
    if(curTrack() == NULL) {
        return;
    }

    float heart = curTrack()->fHeart;
    glm::mat4 anchorBase = glm::translate(curTrack()->startPos) * glm::rotate(TO_RAD(curTrack()->startYaw-90.f), glm::vec3(0.f, 1.f, 0.f));

    glm::vec3 worldPos = glm::vec3(anchorBase * glm::vec4(lastnode->vPosHeart(heart), 1.f));

    QString str1, str2, str3;

    str1 = QString::number(worldPos.x*mOptions->getLengthFactor(), 'f', 3);
    str2 = QString::number(worldPos.y*mOptions->getLengthFactor(), 'f', 3);
    str3 = QString::number(worldPos.z*mOptions->getLengthFactor(), 'f', 3);
    if(worldPos.x >= 0.f) str1.prepend('+');
    if(worldPos.y >= 0.f) str2.prepend('+');
    if(worldPos.z >= 0.f) str3.prepend('+');
    ui->infoPosLabel->setText(QString("%1 / %2 / %3 %4").arg(str1, str2, str3, mOptions->getLengthString()));

    str1 = QString::number(lastnode->fVel*mOptions->getSpeedFactor(), 'f', 3);
    if(lastnode->fVel >= 0.f) str1.prepend('+');
    ui->infoSpeedLabel->setText(str1 + " " + mOptions->getSpeedString());

    str1 = QString::number(lastnode->getDirection()+curTrack()->startYaw, 'f', 3);
    str2 = QString::number(lastnode->getYawChange(), 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoDirLabel->setText(QString("%1%3 (%2%3/s)").arg(str1, str2, QString(QChar(0xb0))));

    str1 = QString::number(lastnode->getPitch(), 'f', 3);
    str2 = QString::number(lastnode->getPitchChange(), 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoPitchLabel->setText(QString("%1%3 (%2%3/s)").arg(str1, str2, QString(QChar(0xb0))));

    float temp = (lastnode->fRollSpeed + lastnode->fSmoothSpeed);
    str1 = QString::number(lastnode->fRoll, 'f', 3);
    str2 = QString::number(temp, 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoRollLabel->setText(QString("%1%3 (%2%3/s)").arg(str1, str2, QString(QChar(0xb0))));


    str1 = QString::number(lastnode->forceNormal + lastnode->smoothNormal, 'f', 3);
    str2 = QString::number(lastnode->forceLateral + lastnode->smoothLateral, 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoNormalLabel->setText(str1 + " g");
    ui->infoLateralLabel->setText(str2 + " g");
}

void MainWindow::setUndoButtons()
{
    trackWidget* mWidget;
    if(ui->tabChooser->currentIndex() == 0) {
        if(ui->projectTab->selTrack) {
            mWidget = ui->projectTab->selTrack->trackWidgetItem;
        } else {
            ui->actionRedo->setEnabled(false);
            ui->actionUndo->setEnabled(false);
            return;
        }
    } else {
        mWidget = (trackWidget*)ui->tabChooser->currentWidget();
    }

    if(mWidget == NULL) {
        ui->actionRedo->setEnabled(false);
        ui->actionUndo->setEnabled(false);
        return;
    }

    if(mWidget->inTrack->mUndoHandler->stackIndex > 0) {
        ui->actionRedo->setEnabled(true);
    } else {
        ui->actionRedo->setEnabled(false);
    }

    if(mWidget->inTrack->mUndoHandler->stackIndex != -1 && mWidget->inTrack->mUndoHandler->stackIndex != mWidget->inTrack->mUndoHandler->lActions.size()) {
        ui->actionUndo->setEnabled(true);
    } else {
        ui->actionUndo->setEnabled(false);
    }
}

void MainWindow::displayStatusMessage(QString message)
{
    ui->statusBar->showMessage(message, 5000);
}

void MainWindow::on_actionOptions_triggered()
{
    mOptions->setGLVersionString(glView->getRendererString());
    mOptions->show();
}

void MainWindow::on_actionConversion_Panel_triggered()
{
    mConversion->show();
}

int MainWindow::getPovPos()
{
    return glView->povPos;
}

QString MainWindow::getCurrentFileName() {
    return currentFileName;
}

void MainWindow::openTab(trackHandler* _track)
{
    this->setUpdatesEnabled(false);
    _track->trackWidgetItem->on_sectionListWidget_itemSelectionChanged();
    if(_track->tabId == -1) {
        _track->tabId = ui->tabChooser->addTab(_track->trackWidgetItem, _track->trackData->name);
    }
    ui->tabChooser->setCurrentWidget(_track->trackWidgetItem);
    this->setUpdatesEnabled(true);
}

void MainWindow::renameTab(trackHandler* _track)
{
    ui->tabChooser->setTabText(_track->tabId, _track->trackData->name);
}

void MainWindow::sectionChanged()
{

}

void MainWindow::on_tabChooser_currentChanged(int index)
{
    if(phantomChanges) return;

    phantomChanges = true;

    if(mGraphWidget) {
        if(mGraphWidget->isVisible()) graphHeight = mGraphWidget->height();
        mGraphWidget->setParent(NULL);
        mGraphWidget = NULL;
    }
    if(index) {
        //this->updatesEnabled(false);
        trackWidget* widget = (trackWidget*)ui->tabChooser->widget(index);
        mGraphWidget = widget->inTrack->graphWidgetItem;
        ui->vertSplitter->insertWidget(1, mGraphWidget);
        mGraphWidget->show();
        mGraphWidget->update();
        ui->vertSplitter->setSizes({ ui->vertSplitter->height() - graphHeight, graphHeight });
    }
    setUndoButtons();
    phantomChanges = false;
}

void MainWindow::on_tabChooser_tabCloseRequested(int index)
{
    if(!index) {
        return;
    }

    trackWidget* widget = (trackWidget*)ui->tabChooser->widget(index);
    widget->clearSelection();
    widget->inTrack->tabId = -1;

    ui->tabChooser->removeTab(index);
}

void MainWindow::keyPressed(QEvent *event)
{
    keyPressEvent((QKeyEvent*)event);
}

void MainWindow::keyReleased(QEvent *event)
{
    keyReleaseEvent((QKeyEvent*)event);
}

void MainWindow::updateProjectWidget()
{
    ui->projectTab->on_trackListWidget_itemSelectionChanged();
}

void MainWindow::showMessage(QString msg, int msec)
{
    emit emitMessage(msg, msec);
}

void MainWindow::hideAll()
{
    ui->menuBar->hide();
    ui->mainToolBar->hide();
    ui->infoFrame->hide();
    if(mGraphWidget) mGraphWidget->hide();
    ui->tabFrame->hide();
    ui->statusBar->hide();
}

void MainWindow::showAll()
{
    ui->menuBar->show();
    ui->mainToolBar->show();
    ui->infoFrame->show();
    if(mGraphWidget) mGraphWidget->show();
    ui->tabFrame->show();
    ui->statusBar->show();
}

void MainWindow::on_actionExport_Model_As_triggered()
{
    mObjectExporter->update();
    mObjectExporter->show();
}

void MainWindow::on_actionExport_triggered()
{
    if(exportScreen->updateBoxes()) {
        exportScreen->doFastExport();
    } else {
        on_actionExportAs_triggered();
    }
}
