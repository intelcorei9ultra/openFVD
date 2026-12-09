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
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QPushButton>
#include <QStandardPaths>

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

    glView = new glViewWidget(ui->splitter);
    glView->setObjectName(QStringLiteral("GraphicsView"));
    glView->setMinimumSize(QSize(0, 0));
    glView->setMouseTracking(true);
    glView->setFocusPolicy(Qt::StrongFocus);
    ui->splitter->addWidget(glView);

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
    #ifndef Q_OS_MAC // on Win / Unix
        tabBar->tabButton(0, QTabBar::RightSide)->resize(0, 0); // hide close button on project tab
    #endif
    #ifdef Q_OS_MAC
        tabBar->tabButton(0, QTabBar::LeftSide)->resize(0, 0); // hide close button on project tab
    #endif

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
    }
    ui->statusBar->showMessage(output, 5000);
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
    switch(shader) {
    case 0:
        ui->actionUseShader0->setChecked(true);
        ui->actionUseShader1->setChecked(false);
        ui->actionUseShader2->setChecked(false);
        ui->actionUseShader3->setChecked(false);
        ui->actionUseShader4->setChecked(false);
        ui->actionUseShader5->setChecked(false);
        break;
    case 1:
        ui->actionUseShader0->setChecked(false);
        ui->actionUseShader1->setChecked(true);
        ui->actionUseShader2->setChecked(false);
        ui->actionUseShader3->setChecked(false);
        ui->actionUseShader4->setChecked(false);
        ui->actionUseShader5->setChecked(false);
        break;
    case 2:
        ui->actionUseShader0->setChecked(false);
        ui->actionUseShader1->setChecked(false);
        ui->actionUseShader2->setChecked(true);
        ui->actionUseShader3->setChecked(false);
        ui->actionUseShader4->setChecked(false);
        ui->actionUseShader5->setChecked(false);
        break;
    case 3:
        ui->actionUseShader0->setChecked(false);
        ui->actionUseShader1->setChecked(false);
        ui->actionUseShader2->setChecked(false);
        ui->actionUseShader3->setChecked(true);
        ui->actionUseShader4->setChecked(false);
        ui->actionUseShader5->setChecked(false);
        break;
    case 4:
        ui->actionUseShader0->setChecked(false);
        ui->actionUseShader1->setChecked(false);
        ui->actionUseShader2->setChecked(false);
        ui->actionUseShader3->setChecked(false);
        ui->actionUseShader4->setChecked(true);
        ui->actionUseShader5->setChecked(false);
        break;
    case 5:
        ui->actionUseShader0->setChecked(false);
        ui->actionUseShader1->setChecked(false);
        ui->actionUseShader2->setChecked(false);
        ui->actionUseShader3->setChecked(false);
        ui->actionUseShader4->setChecked(false);
        ui->actionUseShader5->setChecked(true);
        break;
    }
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
    ui->infoPosLabel->setText(QString("X: ").append(str1).append(mOptions->getLengthString()).append(QString("  Y: ")).append(str2).append(mOptions->getLengthString()).append(QString("  Z: ")).append(str3).append(mOptions->getLengthString()));

    str1 = QString::number(lastnode->fVel*mOptions->getSpeedFactor(), 'f', 3);
    if(lastnode->fVel >= 0.f) str1.prepend('+');
    ui->infoSpeedLabel->setText(QString("Speed: ").append(str1).append(mOptions->getSpeedString()));

    str1 = QString::number(lastnode->getDirection()+curTrack()->startYaw, 'f', 3);
    str2 = QString::number(lastnode->getYawChange(), 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoDirLabel->setText(QString("Yaw: ").append(str1).append(QString("%1 (").arg(QChar(0xb0))).append(str2).append(QString("%1/s)").arg(QChar(0xb0))));

    str1 = QString::number(lastnode->getPitch(), 'f', 3);
    str2 = QString::number(lastnode->getPitchChange(), 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoPitchLabel->setText(QString("Pitch: ").append(str1).append(QString("%1 (").arg(QChar(0xb0))).append(str2).append(QString("%1/s)").arg(QChar(0xb0))));

    float temp = (lastnode->fRollSpeed + lastnode->fSmoothSpeed);
    str1 = QString::number(lastnode->fRoll, 'f', 3);
    str2 = QString::number(temp, 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoRollLabel->setText(QString("Roll: ").append(str1).append(QString("%1 (").arg(QChar(0xb0))).append(str2).append(QString("%1/s)").arg(QChar(0xb0))));


    str1 = QString::number(lastnode->forceNormal + lastnode->smoothNormal, 'f', 3);
    str2 = QString::number(lastnode->forceLateral + lastnode->smoothLateral, 'f', 3);
    if(!str1.startsWith('-')) str1.prepend('+');
    if(!str2.startsWith('-')) str2.prepend('+');
    ui->infoNormalLabel->setText(QString("y-Accel: ").append(str1).append(QString("g")));
    ui->infoLateralLabel->setText(QString("x-Accel: ").append(str2).append(QString("g")));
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
        ui->tabChooser->setCurrentIndex(0); // go to index 0 to apply size changes
        for(int i = 0; i < ui->tabChooser->count(); ++i) {
            ui->tabChooser->widget(i)->setGeometry(0, 0, ui->tabChooser->widget(i)->width(), ui->tabChooser->widget(i)->height()-150);
        }
        ui->tabChooser->setGeometry(0, 0, ui->tabChooser->width(), ui->tabChooser->height()-150);
        ui->tabChooser->setCurrentIndex(index);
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
    ui->centralWidget->layout()->setContentsMargins(0, 0, 0, 0);
    ui->menuBar->hide();
    ui->infoFrame->hide();
    if(mGraphWidget) mGraphWidget->hide();
    ui->tabFrame->hide();
    ui->statusBar->hide();
}

void MainWindow::showAll()
{
    ui->centralWidget->layout()->setContentsMargins(9, 9, 9, 9);
    ui->menuBar->show();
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
