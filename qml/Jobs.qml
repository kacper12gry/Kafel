import QtQuick
import Kafel.Core

// Koniec długich operacji programów (JobViews): powiadomienie po dłuższej pracy i po błędzie, łączny postęp dla dzwonka.
Item {
    id: jobs
    property var shell
    readonly property int count: JobViews.ids.length
    readonly property real progress: {              // średnia; -1 = nic nie trwa
        const all = Object.values(JobViews.items)                       // cała lista naraz: każdy odczyt items to nowa kopia
        return all.length ? all.reduce((sum, j) => sum + Math.max(0, j.progress), 0) / all.length : -1
    }
    // krótszych użytkownik doczekał przy programie (testy skracają)
    readonly property int noticeSeconds: Launcher.environment("KAFEL_TEST_JOB_SECONDS") !== "" ? parseInt(Launcher.environment("KAFEL_TEST_JOB_SECONDS")) : 10

    function name(job) { return Apps.nameForAppId(job.app) || job.app }

    Connections {
        target: JobViews
        function onFinished(job, seconds, silent) {
            if (silent || seconds < jobs.noticeSeconds) return
            const target = job.target, what = job.totalFiles > 1 ? qsTr("pliki: %1").arg(job.totalFiles) : job.subject || target      // subject to ostatni plik
            jobs.shell.toast(qsTr("Zakończono: %1").arg(job.title || jobs.name(job)), what, false,
                             target ? [{ key: "open", label: qsTr("Otwórz") }] : [], target ? () => Launcher.openFile(target) : null)
        }
        function onFailed(job, error) { jobs.shell.toast(qsTr("Nie udało się: %1").arg(job.title || jobs.name(job)), error) }
        function onInterrupted(list) {
            const first = list[0]
            jobs.shell.toast(list.length > 1 ? qsTr("Przerwane zadania: %1").arg(list.length) : qsTr("Nie udało się: %1").arg(first.title || jobs.name(first)),
                             qsTr("Program „%1” zakończył się w trakcie.").arg(jobs.name(first)))
        }
    }
}
