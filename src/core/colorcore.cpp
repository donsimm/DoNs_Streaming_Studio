// P16 Spur B im Kern (Plan P16, 8.2): Hintergrund und Farbwahl. In coreservice.cpp steht je nur ein
// Aufruf.
// B2: Bilder des Nutzers (Plan 5.1) aus userBackgroundDir(), geprüft beim Start und alle 10 s,
// background_files an alle Fenster, geliefert über den Overlay-Server (…/hintergrund/).

#include "coreservice.h"

#include "backgroundfiles.h"
#include "configpaths.h"
#if DSS_CORE_OVERLAY_SERVER
#include "overlayserver.h"
#endif

void CoreService::setupBackgroundFiles()
{
    m_backgroundFiles = new dss::BackgroundFileWatcher(dss::userBackgroundDir(),
                                                       dss::kBackgroundCheckIntervalMs, this);
    connect(m_backgroundFiles, &dss::BackgroundFileWatcher::changed, this,
            [this] { broadcast(backgroundFilesMessage()); });
}

QJsonObject CoreService::backgroundFilesMessage() const
{
    return dss::backgroundFilesMessage(m_backgroundFiles->info());
}

void CoreService::connectBackgroundFiles()
{
#if DSS_CORE_OVERLAY_SERVER
    m_overlayServer->setBackgroundFiles(m_backgroundFiles);
#endif
}
