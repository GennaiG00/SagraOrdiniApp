#include "logindialog.h"
#include "appconfig.h"
#include "product.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QClipboard>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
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

bool looksLikeEmail(const QString &s) {
    const int at = int(s.indexOf('@'));
    return at > 0 && s.indexOf('.', at) > at + 1 && !s.endsWith('.');
}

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

    if (!Account::isConfigured()) {
        auto *warn = new QLabel("Account non ancora configurati: inserisci la chiave Firebase in "
                                "<b>appconfig.h</b> (istruzioni in ACCOUNT_SETUP.md). "
                                "Intanto puoi aprire solo lo schermo cucina.");
        warn->setObjectName("Hint");
        warn->setWordWrap(true);
        v->addWidget(warn);
        v->addSpacing(6);
    }

    pages = new QStackedWidget;
    pages->addWidget(buildLoginPage());
    pages->addWidget(buildSignupPage());
    v->addWidget(pages);

    v->addSpacing(10);
    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("color: rgba(0,0,0,0.12);");
    v->addWidget(sep);
    v->addSpacing(6);

    auto *bottom = new QHBoxLayout;
    auto *kitchen = linkButton("Apri schermo cucina");
    kitchen->setToolTip("Non serve un account, ma serve il codice cucina deciso dalla cassa");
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
        auto *edit = new QLineEdit(pc.value("kitchen/code").toString());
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
        m_kitchenCode = edit->text().trimmed();
        if (m_kitchenCode.isEmpty()) return;
        if (remember->isChecked()) pc.setValue("kitchen/code", m_kitchenCode);
        else pc.remove("kitchen/code");
        m_role = Cucina;
        accept();
    });
    connect(quit, &QPushButton::clicked, this, &QDialog::reject);

    const QString lastEmail = QSettings(AppInfo::Org, AppInfo::App).value("login/lastEmail").toString();
    if (!lastEmail.isEmpty()) {
        emailEdit->setText(lastEmail);
        passwordEdit->setFocus();
    } else {
        emailEdit->setFocus();
    }
}

QWidget *LoginDialog::buildLoginPage() {
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);

    auto *sub = new QLabel("Accedi con l'account della tua sagra");
    sub->setProperty("role", "muted");
    sub->setAlignment(Qt::AlignCenter);
    v->addWidget(sub);
    v->addSpacing(8);

    emailEdit = field("nome@esempio.it");
    passwordEdit = field("Password", true);
    v->addWidget(caption("Email"));
    v->addWidget(emailEdit);
    v->addSpacing(4);
    v->addWidget(caption("Password"));
    v->addWidget(passwordEdit);

    auto *forgot = linkButton("Password dimenticata?");
    v->addWidget(forgot, 0, Qt::AlignRight);

    loginError = new QLabel;
    loginError->setObjectName("ErrorText");
    loginError->setWordWrap(true);
    loginError->setAlignment(Qt::AlignCenter);
    loginError->hide();
    v->addWidget(loginError);

    loginBtn = new QPushButton("Accedi");
    loginBtn->setProperty("variant", "primary");
    loginBtn->setMinimumHeight(46);
    loginBtn->setAutoDefault(false);
    loginBtn->setEnabled(Account::isConfigured());
    v->addWidget(loginBtn);

    auto *toSignup = linkButton("Non hai un account?  Crealo");
    toSignup->setEnabled(Account::isConfigured());
    v->addWidget(toSignup, 0, Qt::AlignHCenter);

    connect(loginBtn, &QPushButton::clicked, this, &LoginDialog::attemptLogin);
    connect(emailEdit, &QLineEdit::returnPressed, passwordEdit, qOverload<>(&QWidget::setFocus));
    connect(passwordEdit, &QLineEdit::returnPressed, this, &LoginDialog::attemptLogin);
    connect(forgot, &QPushButton::clicked, this, &LoginDialog::forgotPassword);
    connect(toSignup, &QPushButton::clicked, this, [this] {
        pages->setCurrentIndex(1);
        suEmail->setText(emailEdit->text().trimmed());
        suName->setFocus();
    });
    return page;
}

QWidget *LoginDialog::buildSignupPage() {
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);

    auto *sub = new QLabel("Crea l'account della tua sagra o associazione");
    sub->setProperty("role", "muted");
    sub->setAlignment(Qt::AlignCenter);
    v->addWidget(sub);
    v->addSpacing(8);

    suName = field("es. Pro Loco San Rocco");
    suEmail = field("nome@esempio.it");
    suPassword = field("almeno 8 caratteri", true);
    suConfirm = field("ripeti la password", true);
    v->addWidget(caption("Nome utente"));
    v->addWidget(suName);
    v->addWidget(caption("Email"));
    v->addWidget(suEmail);
    v->addWidget(caption("Password"));
    v->addWidget(suPassword);
    v->addWidget(suConfirm);

    signupError = new QLabel;
    signupError->setObjectName("ErrorText");
    signupError->setWordWrap(true);
    signupError->setAlignment(Qt::AlignCenter);
    signupError->hide();
    v->addWidget(signupError);

    signupBtn = new QPushButton("Crea account");
    signupBtn->setProperty("variant", "primary");
    signupBtn->setMinimumHeight(46);
    signupBtn->setAutoDefault(false);
    v->addWidget(signupBtn);

    auto *back = linkButton("←  Ho già un account");
    v->addWidget(back, 0, Qt::AlignHCenter);

    connect(signupBtn, &QPushButton::clicked, this, &LoginDialog::attemptSignup);
    connect(suConfirm, &QLineEdit::returnPressed, this, &LoginDialog::attemptSignup);
    connect(back, &QPushButton::clicked, this, [this] {
        pages->setCurrentIndex(0);
        emailEdit->setFocus();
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
    if (!Account::isConfigured()) return;
    const QString email = emailEdit->text().trimmed().toLower();
    const QString password = passwordEdit->text();
    auto fail = [this](const QString &msg) {
        loginError->setText(msg);
        loginError->show();
    };
    if (!looksLikeEmail(email)) return fail("Scrivi un indirizzo email valido.");
    if (password.isEmpty()) return fail("Scrivi la password.");

    setBusy(true);
    const Account::Reply r = Account::signIn(email, password);
    setBusy(false);

    if (r.ok) {
        QSettings(AppInfo::Org, AppInfo::App).setValue("login/lastEmail", email);
        if (finishLogin(r.body["localId"].toString(), r.body["email"].toString(email),
                        r.body["displayName"].toString(), password, true))
            accept();
        return;
    }

    if (r.code == "USER_DISABLED") {
        // l'account è stato bloccato: niente più accesso offline su questo PC
        Account::Local local = Account::loadByEmail(email);
        if (local.exists) {
            local.blocked = true;
            Account::save(local);
        }
        passwordEdit->clear();
        return fail(r.message());
    }

    if (!r.network) {
        passwordEdit->clear();
        passwordEdit->setFocus();
        return fail(r.message());
    }

    // ---- Nessuna connessione: accesso offline con l'ultima verifica fatta su questo PC ----
    const Account::Local local = Account::loadByEmail(email);
    if (!local.exists)
        return fail("Nessuna connessione a internet. Il primo accesso su questo computer richiede internet.");
    if (local.blocked) return fail("Questo account è stato bloccato. Contatta l'assistenza.");
    const qint64 days = local.lastOnline.isValid() ? local.lastOnline.daysTo(QDateTime::currentDateTime()) : 9999;
    if (days > AppConfig::OfflineGraceDays)
        return fail(QString("Nessuna connessione a internet e l'ultima verifica dell'account risale a %1 giorni fa: "
                            "collegati a internet per accedere.").arg(days));
    if (finishLogin(local.uid, local.email, local.displayName, password, false)) accept();
    else {
        passwordEdit->clear();
        fail("Password non corretta (accesso offline).");
    }
}

void LoginDialog::attemptSignup() {
    const QString name = suName->text().simplified();
    const QString email = suEmail->text().trimmed().toLower();
    const QString password = suPassword->text();
    auto fail = [this](const QString &msg) {
        signupError->setText(msg);
        signupError->show();
    };
    if (name.size() < 3) return fail("Il nome utente deve avere almeno 3 caratteri.");
    if (!looksLikeEmail(email)) return fail("Scrivi un indirizzo email valido.");
    if (password.size() < 8) return fail("La password deve avere almeno 8 caratteri.");
    if (password != suConfirm->text()) return fail("Le due password non coincidono.");

    setBusy(true);
    const Account::Reply r = Account::signUp(email, password);
    if (!r.ok) {
        setBusy(false);
        return fail(r.message());
    }
    const QString idToken = r.body["idToken"].toString();
    Account::setDisplayName(idToken, name);
    Account::sendVerifyEmail(idToken);   // facoltativa: conferma che l'email è sua
    setBusy(false);

    QSettings(AppInfo::Org, AppInfo::App).setValue("login/lastEmail", email);
    QMessageBox::information(this, "Account creato",
                             QString("Benvenuto, %1!\n\nTi abbiamo mandato un'email per confermare l'indirizzo.")
                                 .arg(name));
    if (finishLogin(r.body["localId"].toString(), email, name, password, true)) accept();
}

void LoginDialog::forgotPassword() {
    bool ok = false;
    const QString email = QInputDialog::getText(this, "Password dimenticata",
                                                "Scrivi l'email dell'account: ti mandiamo un link\n"
                                                "per scegliere una nuova password.",
                                                QLineEdit::Normal, emailEdit->text().trimmed(), &ok)
                              .trimmed().toLower();
    if (!ok) return;
    if (!looksLikeEmail(email)) {
        QMessageBox::warning(this, "Password dimenticata", "L'indirizzo email non è valido.");
        return;
    }
    setBusy(true);
    const Account::Reply r = Account::sendPasswordReset(email);
    setBusy(false);
    if (r.ok || r.code == "EMAIL_NOT_FOUND") {   // per riservatezza non diciamo se l'email esiste
        QMessageBox::information(this, "Password dimenticata",
                                 "Se l'email è registrata riceverai a breve un link per scegliere una nuova "
                                 "password (controlla anche la posta indesiderata).\n\n"
                                 "Poi torna qui e accedi con la nuova password.");
    } else {
        QMessageBox::warning(this, "Password dimenticata", r.message());
    }
}

// ---------------------------------------------------------------------------
bool LoginDialog::finishLogin(const QString &uid, const QString &email, const QString &displayName,
                              const QString &password, bool online) {
    if (uid.isEmpty()) return false;
    Account::Local local = Account::loadByUid(uid);
    local.uid = uid;
    local.email = email;
    if (!displayName.isEmpty()) local.displayName = displayName;
    if (local.displayName.isEmpty()) local.displayName = email.section('@', 0, 0);

    setBusy(true);
    QByteArray key;
    bool unlocked = false;
    QString newCode;
    if (local.vault.isEmpty()) {
        newCode = Account::createVault(local, password, &key);
        unlocked = true;
    } else {
        unlocked = Account::unlockWithPassword(local, password, &key);
    }
    setBusy(false);

    if (!unlocked) {
        if (!online) return false;   // offline: semplicemente password sbagliata
        // Online la password è giusta ma non apre i dati: è stata reimpostata via email
        if (!recoverAfterPasswordChange(local, password, &key)) return false;
    }
    if (online) {
        local.lastOnline = QDateTime::currentDateTime();
        local.blocked = false;
    }
    Account::save(local);
    if (!newCode.isEmpty()) showRecoveryCode(newCode);

    m_session.uid = uid;
    m_session.email = email;
    m_session.displayName = local.displayName;
    m_session.dataKey = key;
    m_session.offline = !online;
    m_role = Cassa;
    return true;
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
    auto *text = new QLabel("I dati delle tue sagre su questo computer sono cifrati. Se un giorno reimposti la "
                            "password e non ricordi più quella vecchia, questo codice è l'unico modo per "
                            "riaprirli. Scrivilo e tienilo in un posto sicuro: non verrà mostrato di nuovo.");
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

bool LoginDialog::recoverAfterPasswordChange(Account::Local &local, const QString &newPassword, QByteArray *dataKey) {
    for (;;) {
        QDialog d(this);
        d.setWindowTitle("Password cambiata");
        d.setFixedWidth(480);
        auto *v = new QVBoxLayout(&d);
        v->setContentsMargins(26, 24, 26, 22);
        v->setSpacing(10);
        auto *title = new QLabel("Sblocca i dati di questo computer");
        title->setProperty("role", "h1");
        auto *text = new QLabel("La password dell'account è cambiata. Per riaprire gli archivi salvati su questo "
                                "computer scrivi la password precedente oppure il codice di recupero.");
        text->setWordWrap(true);
        text->setProperty("role", "muted");
        auto *input = field("password precedente o codice di recupero", true);
        auto *error = new QLabel;
        error->setObjectName("ErrorText");
        error->hide();
        auto *buttons = new QHBoxLayout;
        auto *reset = linkButton("Non li ho: ricomincia");
        auto *cancel = linkButton("Annulla");
        auto *unlock = new QPushButton("Sblocca");
        unlock->setProperty("variant", "primary");
        buttons->addWidget(reset);
        buttons->addStretch();
        buttons->addWidget(cancel);
        buttons->addWidget(unlock);
        v->addWidget(title);
        v->addWidget(text);
        v->addWidget(input);
        v->addWidget(error);
        v->addLayout(buttons);

        enum { Unlock = 1, Reset = 2 };
        connect(unlock, &QPushButton::clicked, &d, [&d] { d.done(Unlock); });
        connect(input, &QLineEdit::returnPressed, &d, [&d] { d.done(Unlock); });
        connect(reset, &QPushButton::clicked, &d, [&d] { d.done(Reset); });
        connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
        input->setFocus();
        const int result = d.exec();

        if (result == Unlock) {
            setBusy(true);
            const QString secret = input->text();
            const bool ok = Account::unlockWithPassword(local, secret, dataKey) ||
                            Account::unlockWithRecoveryCode(local, secret, dataKey);
            if (ok) Account::rewrapWithPassword(local, newPassword, *dataKey);
            setBusy(false);
            if (ok) return true;
            QMessageBox::warning(this, "Password cambiata", "Né password né codice corrispondono. Riprova.");
            continue;
        }
        if (result == Reset) {
            if (QMessageBox::warning(this, "Ricomincia",
                                     "Gli archivi già presenti su questo computer resteranno chiusi e non "
                                     "potranno più essere aperti (i PDF dei riepiloghi restano leggibili).\n\n"
                                     "Continuare con dati nuovi?",
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                continue;
            const QString code = Account::createVault(local, newPassword, dataKey);
            Account::save(local);
            showRecoveryCode(code);
            return true;
        }
        return false;
    }
}
