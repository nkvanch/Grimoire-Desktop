#pragma once

#include <QByteArray>
#include <QtGlobal>

// One environment variable for the length of a test case, put back as it was however the case ends. A REQUIRE that fails throws, so a
// restore written as the last line of a case does not run, and every later case in the program then opens the wrong store.
class EnvFor {
public:
    EnvFor(const char* name, const QByteArray& value) : name_(name), had_(qEnvironmentVariableIsSet(name)), before_(qgetenv(name)) { qputenv(name, value); }
    ~EnvFor() {
        if (had_) qputenv(name_, before_);
        else qunsetenv(name_);
    }
    EnvFor(const EnvFor&) = delete;
    EnvFor& operator=(const EnvFor&) = delete;

private:
    const char* name_;
    bool had_;
    QByteArray before_;
};
