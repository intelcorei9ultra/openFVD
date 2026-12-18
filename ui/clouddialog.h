#ifndef CLOUDDIALOG_H
#define CLOUDDIALOG_H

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

#include <QDialog>

class MainWindow;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

// File > Cloud Projects: server settings, sign-in and the list of the
// signed-in user's projects.
class CloudDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CloudDialog(MainWindow* window);

    void showEvent(QShowEvent* event) override;

private:
    void showPage();
    void setBusy(bool busy, const QString& text = QString());
    void showError(const QString& text);
    QString selectedName() const;

    void saveServer();
    void signIn(bool createAccount);
    void refresh();
    void openSelected();
    void uploadCurrent();
    void deleteSelected();

    MainWindow* mainWindow;
    QStackedWidget* pages;
    QLabel* status;

    QLineEdit* urlEdit;
    QLineEdit* keyEdit;

    QLineEdit* emailEdit;
    QLineEdit* passwordEdit;
    QPushButton* signInButton;
    QPushButton* signUpButton;

    QLabel* accountLabel;
    QTreeWidget* list;
    QPushButton* openButton;
    QPushButton* uploadButton;
    QPushButton* deleteButton;
};

#endif // CLOUDDIALOG_H
