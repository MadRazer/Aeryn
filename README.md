# Aeryn
Ein schwebendes Dock für Windows 11 x64, geschrieben in C. Aeryn gruppiert offene Fenster, zeigt Live-Vorschauen und bringt die Windows-Schnelleinstellungen in Reichweite.

**1.0 · Vorabversion** — Für Windows kompiliert und mit simulierten Logiktests geprüft. Der Praxistest auf Windows-Hardware steht aus. Die EXE ist unsigniert. Sicherheitswarnungen bitte nicht umgehen.

## Ausprobieren
1. [Aeryn-1.0.zip herunterladen](https://github.com/MadRazer/Aeryn/raw/refs/heads/main/downloads/Aeryn-1.0.zip) und vollständig entpacken.
2. Zuerst **Testmodus.cmd** starten. Die Windows-Taskleiste bleibt sichtbar.
3. Zum Wechsel per Rechtsklick Aeryn beenden und anschließend **Aeryn.exe** starten. Der normale Start blendet die Windows-Taskleiste aus. Autostart ist optional.

**Strg + Alt + F10** holt die Windows-Taskleiste zurück. Reagiert das Dock nicht, Aeryn im Task-Manager beenden und bei Bedarf **restore.cmd** ausführen.

[Versionshinweise und SHA-256-Prüfsumme](RELEASE.md)

## Wechsel von MintDock
MintDock beenden und Aeryn in einen eigenen Ordner entpacken. Beim ersten Start übernimmt Aeryn vorhandene Einstellungen. Wer MintDock automatisch starten lässt, kann die Verknüpfung beim normalen Start auf Aeryn umstellen.

## Bedienung
| Aktion | Ergebnis |
| --- | --- |
| Maus an den Bildschirmrand bewegen | Dock auf diesem Monitor einblenden |
| Zeiger über eine App halten | Fenster einzeln auswählen oder schließen |
| Mit zwei Fingern über den Apps scrollen | Weitere Apps erreichen |
| Über dem Lautsprecher scrollen | Lautstärke ändern |
| Mittelklick auf Lautsprecher | Stummschaltung umschalten |
| Netzwerksymbol anklicken | Windows-Schnelleinstellungen öffnen |
| EXE oder einfache Verknüpfung ins Dock ziehen | App anheften |

Das Dock wechselt zwischen Monitoren. Es zeigt Fenster, keine einzelnen Browser-Tabs. Die Netzwerk-Anzeige erkennt aktive Adapter. Sie prüft die Internetverbindung nicht.

## Bauen und aktualisieren
[Die Anleitung](Liesmich.txt) enthält den Build-Befehl für Zig 0.13.0, Hinweise zu Einschränkungen und Schritte zur Wiederherstellung. Updates erfolgen manuell. Dazu Aeryn beenden und die Dateien im bisherigen Ordner ersetzen.
