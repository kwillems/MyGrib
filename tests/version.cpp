#include "Version.h"
#include <QDebug>

int main()
{
    const QStringList versions = {"1.0.0-beta.1", "1.0.0-beta.2", "1.0.0", "1.2.7", "1.3.0-beta.1", "1.3.0-beta.2",
                                  "1.3.0-beta.10", "1.3.0", "1.3.1"};
    for (qsizetype i = 0; i < versions.size(); ++i) {
        for (qsizetype j = 0; j < versions.size(); ++j) {
            if (Version::compare(versions[i], versions[j]) != (i > j) - (i < j)) {
                qCritical() << "Unexpected order" << versions[i] << versions[j];
                return 1;
            }
        }
    }
    return Version::compare("1.3", "1.3.0") == 0 ? 0 : 1;
}
