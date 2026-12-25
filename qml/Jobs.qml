import QtQuick
import Kafel.Core

// Koniec długich operacji programów (JobViews): powiadomienie po dłuższej pracy i po błędzie, łączny postęp dla dzwonka.
Item {
    id: jobs
    property var shell
    readonly property int count: JobViews.ids.length
    readonly property real progress: {              // średnia; -1 = nic nie trwa
        const all = JobViews.ids.map(id => JobViews.items[id]).filter(j => j)
        return all.length ? all.reduce((sum, j) => sum + Math.max(0, j.progress), 0) / all.length : -1
    }
    // krótszych użytkownik doczekał przy programie (testy skracają)
    readonly property int noticeSeconds: Launcher.environment("KAFEL_TEST_JOB_SECONDS") !== "" ? parseInt(Launcher.environment("KAFEL_TEST_JOB_SECONDS")) : 10

    function plain(t) { return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;") }     // treść dymka to StyledText
    function name(job) { return Apps.nameForAppId(job.app) || job.app }

    Connections {
        target: JobViews
        function onFinished(job, seconds, silent) {
            if (silent || seconds < jobs.noticeSeconds) return
            const target = job.target, what = job.totalFiles > 1 ? qsTr("pliki: %1").arg(job.totalFiles) : job.subject || target      // subject to ostatni plik
            jobs.shell.toast(qsTr("Zakończono: %1").arg(job.title || jobs.name(job)), jobs.plain(what), false,
                             target ? [{ key: "open", label: qsTr("Otwórz") }] : [], target ? () => Launcher.openFile(target) : null)
        }
        function onFailed(job, error) {
            jobs.shell.toast(qsTr("Nie udało się: %1").arg(job.title || jobs.name(job)),
                             jobs.plain(error || qsTr("Program „%1” zakończył się w trakcie.").arg(jobs.name(job))))
        }
    }
}
