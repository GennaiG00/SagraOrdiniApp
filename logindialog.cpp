#include "logindialog.h"
#include "crypto.h"
#include "kitchenlink.h"
#include "product.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QClipboard>
#include <QComboBox>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

QLabel *caption(const QString &text) {
    auto *l = new QLabel(text);
    l->setProperty("role", "h2");
    return l;
}

QLineEdit *field(const QString &placeholder, bool password = false) {
    auto *e = new QLineEdit;
    e->setPlaceholderText(placeholder);
    e->setMinimumHeight(42);
    if (password) e->setEchoMode(QLineEdit::Password);
    return e;
}

QPushButton *linkButton(const QString &text) {
    auto *b = new QPushButton(text);
    b->setProperty("variant", "ghost");
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}

constexpr int MinPassword = 8;

} // namespace

LoginDialog::LoginDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Accedi — Sagra Ordini");
    setFixedWidth(440);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(34, 28, 34, 24);
    v->setSpacing(6);

    auto *badge = new QLabel;
    badge->setFixedSize(72, 72);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(QIcon(":/resources/icon.png").pixmap(72, 72));
    v->addWidget(badge, 0, Qt::AlignHCenter);
    v->addSpacing(4);
    auto *title = new QLabel("Sagra Ordini");
    title->setObjectName("LoginTitle");
    title->setAlignment(Qt::AlignCenter);
    v->addWidget(title);
    v->addSpacing(10);

    pages = new QStackedWidget;
    pages->addWidget(buildLoginPage());
    pages->addWidget(buildCreatePage());
    v->addWidget(pages);

    v->addSpacing(10);
    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("color: rgba(0,0,0,0.12);");
    v->addWidget(sep);
    v->addSpacing(6);

    auto *bottom = new QHBoxLayout;
    auto *kitchen = linkButton("Apri schermo cucina");
    kitchen->setToolTip("Non serve un profilo, ma serve il codice cucina deciso dalla cassa");
    auto *quit = linkButton("Esci");
    bottom->addWidget(kitchen);
    bottom->addStretch();
    bottom->addWidget(quit);
    v->addLayout(bottom);

    connect(kitchen, &QPushButton::clicked, this, [this] {
        // Codice di accesso alla cucina: lo controlla la cassa quando lo schermo si collega
        QSettings pc(AppInfo::Org, AppInfo::App);
        QDialog d(this);
        d.setWindowTitle("Schermo cucina");
        d.setMinimumWidth(380);
        auto *dv = new QVBoxLayout(&d);
        dv->setContentsMargins(24, 22, 24, 20);
        dv->setSpacing(10);
        auto *t = new QLabel("Codice cucina");
        t->setProperty("role", "h1");
        auto *s = new QLabel("Scrivi il codice che trovi sulla cassa (Menu ☰ → Codice cucina).");
        s->setProperty("role", "muted");
        s->setWordWrap(true);
        auto *edit = new QLineEdit(QString::fromUtf8(
            Crypto::unprotectLocal(QByteArray::fromBase64(pc.value("kitchen/savedCode").toByteArray()))));
        edit->setEchoMode(QLineEdit::Password);
        edit->setPlaceholderText("Codice");
        auto *remember = new QCheckBox("Ricorda su questo computer");
        remember->setChecked(!edit->text().isEmpty());
        auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        box->button(QDialogButtonBox::Ok)->setText("Apri cucina");
        box->button(QDialogButtonBox::Ok)->setProperty("variant", "primary");
        dv->addWidget(t);
        dv->addWidget(s);
        dv->addWidget(edit);
        dv->addWidget(remember);
        dv->addWidget(box);
        connect(box, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        edit->setFocus();
        if (d.exec() != QDialog::Accepted) return;
        pc.remove("kitchen/code");   // codice in chiaro delle versioni precedenti
        m_kitchenCode = KitchenLink::normalizeCode(edit->text());
        if (m_kitchenCode.size() != KitchenLink::CodeLength) {
            QMessageBox::warning(this, "Codice cucina",
                                 QString("Il codice è di %1 caratteri, per esempio ABCDE-FGHJK.").arg(KitchenLink::CodeLength));
            return;
        }
        if (remember->isChecked())
            pc.setValue("kitchen/savedCode", Crypto::protectLocal(m_kitchenCode.toUtf8()).toBase64());
        else pc.remove("kitchen/savedCode");
        m_role = Cucina;
        accept();
    });
    connect(quit, &QPushButton::clicked, this, &QDialog::reject);

    reloadProfiles(QSettings(AppInfo::Org, AppInfo::App).value("login/lastProfile").toString());
}

void LoginDialog::reloadProfiles(const QString &selectUid) {
    m_profiles = Account::all();
    profileBox->clear();
    for (const auto &p : m_profiles) profileBox->addItem(p.displayName, p.uid);
    if (!m_profiles.isEmpty()) profileBox->setCurrentIndex(qMax(0, profileBox->findData(selectUid)));
    backBtn->setVisible(!m_profiles.isEmpty());
    pages->setCurrentIndex(m_profiles.isEmpty() ? 1 : 0);   // primo avvio: si crea il profilo
    if (m_profiles.isEmpty()) newName->setFocus();
    else passwordEdit->setFocus();
}

QWidget *LoginDialog::buildLoginPage() {
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);

    auto *sub = new QLabel("Scegli il tuo profilo e scrivi la password");
    sub->setProperty("role", "muted");
    sub->setAlignment(Qt::AlignCenter);
    v->addWidget(sub);
    v->addSpacing(8);

    profileBox = new QComboBox;
    profileBox->setMinimumHeight(42);
    passwordEdit = field("Password", true);
    v->addWidget(caption("Profilo"));
    v->addWidget(profileBox);
    v->addSpacing(4);
    v->addWidget(caption("Password"));
    v->addWidget(passwordEdit);

    auto *change = linkButton("Cambia o recupera la password");
    v->addWidget(change, 0, Qt::AlignRight);

    loginError = new QLabel;
    loginError->setObjectName("ErrorText");
    loginError->setWordWrap(true);
    loginError->setAlignment(Qt::AlignCenter);
    loginError->hide();
    v->addWidget(loginError);

    auto *loginBtn = new QPushButton("Entra");
    loginBtn->setProperty("variant", "primary");
    loginBtn->setMinimumHeight(46);
    loginBtn->setAutoDefault(false);
    v->addWidget(loginBtn);

    auto *toCreate = linkButton("Crea un nuovo profilo");
    v->addWidget(toCreate, 0, Qt::AlignHCenter);

    connect(loginBtn, &QPushButton::clicked, this, &LoginDialog::attemptLogin);
    connect(passwordEdit, &QLineEdit::returnPressed, this, &LoginDialog::attemptLogin);
    connect(change, &QPushButton::clicked, this, &LoginDialog::changePassword);
    connect(toCreate, &QPushButton::clicked, this, [this] {
        pages->setCurrentIndex(1);
        newName->setFocus();
    });
    return page;
}

QWidget *LoginDialog::buildCreatePage() {
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);

    auto *sub = new QLabel("Crea il profilo della tua sagra su questo computer.\nNon servono internet né email.");
    sub->setProperty("role", "muted");
    sub->setAlignment(Qt::AlignCenter);
    v->addWidget(sub);
    v->addSpacing(8);

    newName = field("es. Pro Loco San Rocco");
    newName->setMaxLength(40);
    newPassword = field(QString("almeno %1 caratteri").arg(MinPassword), true);
    newConfirm = field("ripeti la password", true);
    v->addWidget(caption("Nome del profilo"));
    v->addWidget(newName);
    v->addWidget(caption("Password"));
    v->addWidget(newPassword);
    v->addWidget(newConfirm);

    createError = new QLabel;
    createError->setObjectName("ErrorText");
    createError->setWordWrap(true);
    createError->setAlignment(Qt::AlignCenter);
    createError->hide();
    v->addWidget(createError);

    auto *createBtn = new QPushButton("Crea profilo");
    createBtn->setProperty("variant", "primary");
    createBtn->setMinimumHeight(46);
    createBtn->setAutoDefault(false);
    v->addWidget(createBtn);

    backBtn = linkButton("←  Ho già un profilo");
    v->addWidget(backBtn, 0, Qt::AlignHCenter);

    connect(createBtn, &QPushButton::clicked, this, &LoginDialog::attemptCreate);
    connect(newConfirm, &QLineEdit::returnPressed, this, &LoginDialog::attemptCreate);
    connect(backBtn, &QPushButton::clicked, this, [this] {
        pages->setCurrentIndex(0);
        passwordEdit->setFocus();
    });
    return page;
}

void LoginDialog::setBusy(bool busy) {
    pages->setEnabled(!busy);
    if (busy) QApplication::setOverrideCursor(Qt::WaitCursor);
    else QApplication::restoreOverrideCursor();
}

// ---------------------------------------------------------------------------
void LoginDialog::attemptLogin() {
    const int index = profileBox->currentIndex();
    if (index < 0) return;
    Account::Local profile = m_profiles[index];
    const QString password = passwordEdit->text();

    setBusy(true);
    QByteArray key;
    const bool ok = Account::unlockWithPassword(profile, password, &key);
    if (ok && Account::needsRewrap(profile)) {
        Account::rewrapWithPassword(profile, password, key);
        Account::save(profile);   // se non riesce resta valida la versione precedente
    }
    setBusy(false);
    if (!ok) {
        loginError->setText("Password non corretta.");
        loginError->show();
        passwordEdit->clear();
        passwordEdit->setFocus();
        return;
    }
    enter(profile, key);
}

void LoginDialog::attemptCreate() {
    const QString name = newName->text().simplified();
    const QString password = newPassword->text();
    auto fail = [this](const QString &msg) {
        createError->setText(msg);
        createError->show();
    };
    if (name.size() < 3) return fail("Il nome deve avere almeno 3 caratteri.");
    for (const auto &p : m_profiles)
        if (p.displayName.compare(name, Qt::CaseInsensitive) == 0) return fail("Esiste già un profilo con questo nome.");
    if (password.size() < MinPassword) return fail(QString("La password deve avere almeno %1 caratteri.").arg(MinPassword));
    if (password != newConfirm->text()) return fail("Le due password non coincidono.");

    setBusy(true);
    QByteArray key;
    QString code;
    const Account::Local profile = Account::create(name, password, &key, &code);
    const bool saved = Account::save(profile);
    setBusy(false);
    if (!saved) return fail("Non è stato possibile salvare il profilo su questo computer.");
    showRecoveryCode(code);
    enter(profile, key);
}

void LoginDialog::enter(const Account::Local &profile, const QByteArray &key) {
    QSettings pc(AppInfo::Org, AppInfo::App);
    pc.setValue("login/lastProfile", profile.uid);
    pc.remove("login/lastEmail");   // versioni precedenti
    m_session.uid = profile.uid;
    m_session.displayName = profile.displayName;
    m_session.dataKey = key;
    m_role = Cassa;
    accept();
}

// Serve la password attuale oppure il codice di recupero
void LoginDialog::changePassword() {
    const int index = profileBox->currentIndex();
    if (index < 0) return;
    Account::Local profile = m_profiles[index];

    QDialog d(this);
    d.setWindowTitle("Cambia password");
    d.setFixedWidth(480);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(26, 24, 26, 22);
    v->setSpacing(10);
    auto *title = new QLabel("Cambia o recupera la password");
    title->setProperty("role", "h1");
    auto *text = new QLabel("Scrivi la password attuale oppure, se l'hai dimenticata, il codice di recupero che hai "
                            "conservato quando hai creato il profilo.");
    text->setWordWrap(true);
    text->setProperty("role", "muted");
    auto *secret = field("password attuale o codice di recupero", true);
    auto *password = field(QString("nuova password (almeno %1 caratteri)").arg(MinPassword), true);
    auto *confirm = field("ripeti la nuova password", true);
    auto *error = new QLabel;
    error->setObjectName("ErrorText");
    error->setWordWrap(true);
    error->hide();
    auto *box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Save)->setText("Cambia password");
    box->button(QDialogButtonBox::Save)->setProperty("variant", "primary");
    box->button(QDialogButtonBox::Cancel)->setText("Annulla");
    v->addWidget(title);
    v->addWidget(text);
    v->addWidget(secret);
    v->addWidget(password);
    v->addWidget(confirm);
    v->addWidget(error);
    v->addWidget(box);

    connect(box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(box, &QDialogButtonBox::accepted, &d, [&] {
        auto fail = [error](const QString &msg) {
            error->setText(msg);
            error->show();
        };
        if (password->text().size() < MinPassword)
            return fail(QString("La nuova password deve avere almeno %1 caratteri.").arg(MinPassword));
        if (password->text() != confirm->text()) return fail("Le due password non coincidono.");
        setBusy(true);
        QByteArray key;
        const bool ok = Account::unlockWithPassword(profile, secret->text(), &key) ||
                        Account::unlockWithRecoveryCode(profile, secret->text(), &key);
        if (ok) Account::rewrapWithPassword(profile, password->text(), key);
        setBusy(false);
        if (!ok) return fail("Né la password né il codice corrispondono.");
        if (!Account::save(profile)) return fail("Non è stato possibile salvare la nuova password.");
        d.accept();
    });
    secret->setFocus();
    if (d.exec() != QDialog::Accepted) return;
    reloadProfiles(profile.uid);
    QMessageBox::information(this, "Cambia password", "Password cambiata. Ora puoi entrare con quella nuova.\n\n"
                                                      "Il codice di recupero resta lo stesso.");
}

void LoginDialog::showRecoveryCode(const QString &code) {
    QDialog d(this);
    d.setWindowTitle("Codice di recupero");
    d.setFixedWidth(480);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(26, 24, 26, 22);
    v->setSpacing(10);
    auto *title = new QLabel("Conserva questo codice");
    title->setProperty("role", "h1");
    auto *text = new QLabel("I dati delle tue sagre su questo computer sono cifrati. Se dimentichi la password, "
                            "questo codice è l'unico modo per riaprirli: nessun altro può recuperarli. "
                            "Scrivilo e tienilo in un posto sicuro: non verrà mostrato di nuovo.");
    text->setWordWrap(true);
    text->setProperty("role", "muted");
    auto *codeLabel = new QLabel(code);
    codeLabel->setAlignment(Qt::AlignCenter);
    codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    codeLabel->setStyleSheet("font-family: Menlo, Consolas, monospace; font-size: 22px; font-weight: 700;"
                             "padding: 14px; border: 1px dashed palette(mid); border-radius: 8px;");
    auto *copy = linkButton("Copia negli appunti");
    auto *check = new QCheckBox("Ho scritto il codice in un posto sicuro");
    auto *ok = new QPushButton("Continua");
    ok->setProperty("variant", "primary");
    ok->setEnabled(false);
    ok->setMinimumHeight(42);
    v->addWidget(title);
    v->addWidget(text);
    v->addWidget(codeLabel);
    v->addWidget(copy, 0, Qt::AlignHCenter);
    v->addWidget(check);
    v->addWidget(ok);
    connect(copy, &QPushButton::clicked, &d, [code] { QGuiApplication::clipboard()->setText(code); });
    connect(check, &QCheckBox::toggled, ok, &QWidget::setEnabled);
    connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
    d.exec();
}
