// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinSwitch/Localization.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <picojson.h>

#include "Common/FileUtil.h"
#include "Common/IOFile.h"
#include "Common/JsonUtil.h"
#include "DolphinSwitch/SystemLanguage.h"
#include "DolphinSwitch/Deko3DName.h"

namespace DolphinSwitch
{
namespace
{
constexpr std::array<LauncherLanguage, 9> LANGUAGES = {{{"system", "System"},
                                                        {"en", "English"},
                                                        {"fr", "Français"},
                                                        {"de", "Deutsch"},
                                                        {"es", "Español"},
                                                        {"it", "Italiano"},
                                                        {"pt", "Português"},
                                                        {"zh-CN", "Chinese (Simplified)"},
                                                        {"zh-TW", "Chinese (Traditional)"}}};

struct LauncherTranslation
{
  std::string_view source;
  std::string_view fr;
  std::string_view de;
  std::string_view es;
  std::string_view it;
  std::string_view pt;
  // Empty where the Chinese catalogs have the text.
  std::string_view zh_cn{};
  std::string_view zh_tw{};
};

// Launcher strings missing from Dolphin's gettext catalog; the rest comes from the catalog
// (Languages/po).
#define LSFG_LABEL "LSFG 2x (Vulkan / " DEKO3D_DISPLAY_NAME ")"
constexpr std::array LAUNCHER_TRANSLATIONS = {
    LauncherTranslation{"System", "Système", "System", "Sistema", "Sistema", "Sistema"},
    LauncherTranslation{"Language", "Langue", "Sprache", "Idioma", "Lingua", "Idioma"},
    LauncherTranslation{"Dolphin is running in applet mode.", "Dolphin fonctionne en mode applet.",
                        "Dolphin läuft im Applet-Modus.",
                        "Dolphin se está ejecutando en modo applet.",
                        "Dolphin è in esecuzione in modalità applet.",
                        "O Dolphin está em execução no modo applet."},
    LauncherTranslation{
        "Applet mode has limited memory and is not suitable for emulation.",
        "Le mode applet dispose de peu de mémoire et ne convient pas à l'émulation.",
        "Der Applet-Modus hat wenig Speicher und eignet sich nicht zur Emulation.",
        "El modo applet tiene memoria limitada y no es adecuado para emular.",
        "La modalità applet ha memoria limitata e non è adatta all'emulazione.",
        "O modo applet tem memória limitada e não é adequado para emulação."},
    LauncherTranslation{
        "Install a HOME Menu shortcut to run Dolphin with full memory and normal performance.",
        "Installez un raccourci dans le menu HOME pour utiliser toute la mémoire et les "
        "performances normales.",
        "Installiere eine HOME-Menü-Verknüpfung, damit Dolphin mit vollem Speicher und normaler "
        "Leistung läuft.",
        "Instala un acceso directo en el menú HOME para usar toda la memoria y el rendimiento "
        "normal.",
        "Installa un collegamento nel menu HOME per usare tutta la memoria e le prestazioni "
        "normali.",
        "Instale um atalho no Menu HOME para usar toda a memória e o desempenho normal."},
    LauncherTranslation{"Install Dolphin to HOME Menu", "Installer Dolphin dans le menu HOME",
                        "Dolphin im HOME-Menü installieren", "Instalar Dolphin en el menú HOME",
                        "Installa Dolphin nel menu HOME", "Instalar o Dolphin no Menu HOME"},
    LauncherTranslation{
        "Installing HOME Menu shortcut...", "Installation du raccourci du menu HOME...",
        "HOME-Menü-Verknüpfung wird installiert...",
        "Instalando el acceso directo del menú HOME...",
        "Installazione del collegamento nel menu HOME...", "A instalar o atalho do Menu HOME..."},
    LauncherTranslation{
        "Dolphin was installed on the HOME Menu.", "Dolphin a été installé dans le menu HOME.",
        "Dolphin wurde im HOME-Menü installiert.", "Dolphin se instaló en el menú HOME.",
        "Dolphin è stato installato nel menu HOME.", "O Dolphin foi instalado no Menu HOME."},
    LauncherTranslation{
        "You can close this installer and launch Dolphin from HOME.",
        "Vous pouvez fermer cet installateur et lancer Dolphin depuis le menu HOME.",
        "Du kannst diesen Installer schließen und Dolphin über das HOME-Menü starten.",
        "Puedes cerrar este instalador e iniciar Dolphin desde el menú HOME.",
        "Puoi chiudere il programma di installazione e avviare Dolphin dal menu HOME.",
        "Pode fechar este instalador e iniciar o Dolphin a partir do Menu HOME."},
    LauncherTranslation{"Installation failed", "Échec de l'installation",
                        "Installation fehlgeschlagen", "Error de instalación",
                        "Installazione non riuscita", "Falha na instalação"},
    LauncherTranslation{"Try again", "Réessayer", "Erneut versuchen", "Reintentar", "Riprova",
                        "Tentar novamente"},
    LauncherTranslation{"Install", "Installer", "Installieren", "Instalar", "Installa", "Instalar"},
    LauncherTranslation{"Exit", "Quitter", "Beenden", "Salir", "Esci", "Sair"},
    LauncherTranslation{"Reset", "Réinitialiser", "Zurücksetzen", "Restablecer", "Ripristina",
                        "Repor"},
    LauncherTranslation{"Setting reset to default", "Paramètre réinitialisé à sa valeur par défaut",
                        "Einstellung auf Standardwert zurückgesetzt",
                        "Ajuste restablecido al valor predeterminado",
                        "Impostazione ripristinata al valore predefinito",
                        "Definição reposta para o valor predefinido"},
    LauncherTranslation{"Loading game library...", "Chargement de la bibliothèque...",
                        "Spielebibliothek wird geladen...", "Cargando la biblioteca de juegos...",
                        "Caricamento della raccolta giochi...",
                        "A carregar a biblioteca de jogos..."},
    LauncherTranslation{"The first page will appear as soon as it is ready.",
                        "La première page s'affichera dès qu'elle sera prête.",
                        "Die erste Seite erscheint, sobald sie bereit ist.",
                        "La primera página aparecerá en cuanto esté lista.",
                        "La prima pagina apparirà non appena sarà pronta.",
                        "A primeira página aparecerá assim que estiver pronta."},
    LauncherTranslation{"Installed", "Installé", "Installiert", "Instalado", "Installato",
                        "Instalado"},
    LauncherTranslation{"Theme", "Thème", "Design", "Tema", "Tema", "Tema"},
    LauncherTranslation{"Start page", "Page de démarrage", "Startseite", "Página de inicio",
                        "Pagina iniziale", "Página inicial", "启动页面", "啟動頁面"},
    LauncherTranslation{
        "Chooses the tab the launcher opens on. The game you played last is selected.",
        "Choisit l'onglet affiché à l'ouverture du lanceur. Le dernier jeu lancé est "
        "sélectionné.",
        "Wählt den Tab, mit dem der Launcher startet. Das zuletzt gespielte Spiel ist "
        "ausgewählt.",
        "Elige la pestaña con la que se abre el lanzador. Queda seleccionado el último juego "
        "que jugaste.",
        "Sceglie la scheda con cui si apre il launcher. È selezionato l'ultimo gioco avviato.",
        "Escolhe o separador com que o launcher abre. Fica selecionado o último jogo que jogou.",
        "选择启动器打开时显示的标签页。会选中你上次游玩的游戏。",
        "選擇啟動器開啟時顯示的分頁。會選取你上次遊玩的遊戲。"},
    LauncherTranslation{"Games per row", "Jeux par ligne", "Spiele pro Zeile", "Juegos por fila",
                        "Giochi per riga", "Jogos por linha"},
    LauncherTranslation{"Rows per page", "Lignes par page", "Zeilen pro Seite", "Filas por página",
                        "Righe per pagina", "Linhas por página"},
    LauncherTranslation{"Show game titles", "Afficher les titres des jeux", "Spieltitel anzeigen",
                        "Mostrar títulos de juegos", "Mostra i titoli dei giochi",
                        "Mostrar títulos dos jogos"},
    LauncherTranslation{"Show region flags", "Afficher les drapeaux de région",
                        "Regionsflaggen anzeigen", "Mostrar banderas de región",
                        "Mostra bandiere regionali", "Mostrar bandeiras de região"},
    LauncherTranslation{"Show custom settings badges",
                        "Afficher les indicateurs de paramètres personnalisés",
                        "Markierungen für benutzerdefinierte Einstellungen anzeigen",
                        "Mostrar indicadores de ajustes personalizados",
                        "Mostra indicatori delle impostazioni personalizzate",
                        "Mostrar indicadores de definições personalizadas"},
    LauncherTranslation{"UI animations", "Animations de l'interface", "UI-Animationen",
                        "Animaciones de la interfaz", "Animazioni dell'interfaccia",
                        "Animações da interface"},
    LauncherTranslation{"Sound effects", "Effets sonores", "Soundeffekte", "Efectos de sonido",
                        "Effetti sonori", "Efeitos sonoros"},
    LauncherTranslation{"Wii pointer", "Pointeur Wii", "Wii-Zeiger", "Puntero de Wii",
                        "Puntatore Wii", "Ponteiro do Wii"},
    LauncherTranslation{"Gyro", "Gyroscope", "Gyroskop", "Giroscopio", "Giroscopio",
                        "Giroscópio"},
    LauncherTranslation{"Touchscreen", "Écran tactile", "Touchscreen", "Pantalla táctil",
                        "Touchscreen", "Tela sensível ao toque"},
    LauncherTranslation{"Joy-Con mouse", "Souris Joy-Con", "Joy-Con-Maus", "Ratón Joy-Con",
                        "Mouse Joy-Con", "Mouse Joy-Con"},
    LauncherTranslation{"CPU Boost", "Boost CPU", "CPU-Boost", "Impulso de CPU", "Boost CPU",
                        "Impulso da CPU"},
    LauncherTranslation{"Higher CPU clock, lower GPU clock",
                        "Fréquence CPU plus haute, fréquence GPU plus basse",
                        "Höherer CPU-Takt, niedrigerer GPU-Takt",
                        "Mayor frecuencia de CPU, menor frecuencia de GPU",
                        "Frequenza CPU più alta, frequenza GPU più bassa",
                        "Relógio da CPU mais alto, relógio da GPU mais baixo"},
    LauncherTranslation{"Check updates at boot", "Vérifier au démarrage",
                        "Beim Start nach Updates suchen", "Buscar actualizaciones al iniciar",
                        "Controlla aggiornamenti all'avvio", "Procurar atualizações ao iniciar"},
    LauncherTranslation{"Check for Updates", "Rechercher des mises à jour", "Nach Updates suchen",
                        "Buscar actualizaciones", "Controlla aggiornamenti",
                        "Procurar atualizações"},
    LauncherTranslation{"Library & storage", "Bibliothèque et stockage", "Bibliothek & Speicher",
                        "Biblioteca y almacenamiento", "Libreria e archiviazione",
                        "Biblioteca e armazenamento"},
    LauncherTranslation{"Download covers", "Télécharger les jaquettes", "Cover herunterladen",
                        "Descargar carátulas", "Scarica copertine", "Transferir capas"},
    LauncherTranslation{"Download covers?", "Télécharger les jaquettes ?", "Cover herunterladen?",
                        "¿Descargar las carátulas?", "Scaricare le copertine?",
                        "Transferir as capas?"},
    LauncherTranslation{"Downloading covers", "Téléchargement des jaquettes",
                        "Cover werden heruntergeladen", "Descargando carátulas",
                        "Download delle copertine", "A transferir capas"},
    LauncherTranslation{"Safely eject", "Éjecter en toute sécurité", "Sicher auswerfen",
                        "Expulsar de forma segura", "Espelli in sicurezza", "Ejetar com segurança"},
    LauncherTranslation{"Exit Dolphin?", "Quitter Dolphin ?", "Dolphin beenden?",
                        "¿Salir de Dolphin?", "Uscire da Dolphin?", "Sair do Dolphin?"},
    LauncherTranslation{
        "Play this game with another Nintendo Switch or Nintendo Switch 2 console?",
        "Jouer à ce jeu avec une autre console Nintendo Switch ou Nintendo Switch 2 ?",
        "Dieses Spiel mit einer anderen Nintendo Switch oder Nintendo Switch 2 spielen?",
        "¿Jugar a este juego con otra consola Nintendo Switch o Nintendo Switch 2?",
        "Giocare a questo gioco con un'altra console Nintendo Switch o Nintendo Switch 2?",
        "Jogar este jogo com outra consola Nintendo Switch ou Nintendo Switch 2?"},
    LauncherTranslation{"kaiHEN must be running in a game that supports GameShare.",
                        "kaiHEN doit tourner dans un jeu compatible avec GameShare.",
                        "kaiHEN muss in einem Spiel laufen, das GameShare unterstützt.",
                        "kaiHEN debe ejecutarse en un juego compatible con GameShare.",
                        "kaiHEN deve essere in esecuzione in un gioco che supporta GameShare.",
                        "O kaiHEN tem de estar a correr num jogo compatível com GameShare."},
    LauncherTranslation{
        "Active scans and network operations will be cancelled safely.",
        "Les analyses et opérations réseau actives seront annulées en toute sécurité.",
        "Aktive Scans und Netzwerkvorgänge werden sicher abgebrochen.",
        "Los análisis y las operaciones de red activos se cancelarán de forma segura.",
        "Le scansioni e le operazioni di rete attive verranno annullate in sicurezza.",
        "As análises e operações de rede ativas serão canceladas com segurança."},
    LauncherTranslation{"Return to the HOME Menu?", "Retourner au menu HOME ?",
                        "Zum HOME-Menü zurückkehren?", "¿Volver al menú HOME?",
                        "Tornare al menu HOME?", "Voltar ao Menu HOME?"},
    LauncherTranslation{"Closing Dolphin...", "Fermeture de Dolphin...", "Dolphin wird beendet...",
                        "Cerrando Dolphin...", "Chiusura di Dolphin...", "A fechar o Dolphin..."},
    LauncherTranslation{"Finishing background operations safely.",
                        "Finalisation sécurisée des opérations en arrière-plan.",
                        "Hintergrundvorgänge werden sicher abgeschlossen.",
                        "Finalizando de forma segura las operaciones en segundo plano.",
                        "Completamento sicuro delle operazioni in background.",
                        "A concluir as operações em segundo plano com segurança."},
    LauncherTranslation{"Frame Generation", "Génération d'images", "Frame-Generierung",
                        "Generación de fotogramas", "Generazione fotogrammi",
                        "Geração de fotogramas"},
    LauncherTranslation{"CPU / Emulation", "CPU / Émulation", "CPU / Emulation", "CPU / Emulación",
                        "CPU / Emulazione", "CPU / Emulação"},
    LauncherTranslation{"GameCube & Wii", "GameCube et Wii", "GameCube & Wii", "GameCube y Wii",
                        "GameCube e Wii", "GameCube e Wii"},
    LauncherTranslation{"Controller / Input", "Manette / Entrées", "Controller / Eingabe",
                        "Mando / Entrada", "Controller / Input", "Comando / Entrada"},
    LauncherTranslation{"Online & accounts", "En ligne et comptes", "Online & Konten",
                        "En línea y cuentas", "Online e account", "Online e contas"},
    LauncherTranslation{"Settings", "Paramètres", "Einstellungen", "Ajustes", "Impostazioni",
                        "Definições"},
    LauncherTranslation{"Choose", "Choisir", "Auswählen", "Elegir", "Scegli", "Escolher"},
    LauncherTranslation{"Change", "Modifier", "Ändern", "Cambiar", "Cambia", "Alterar"},
    LauncherTranslation{"Info", "Infos", "Info", "Info", "Info", "Info"},
    LauncherTranslation{"Back", "Retour", "Zurück", "Atrás", "Indietro", "Voltar"},
    LauncherTranslation{"On", "Activé", "Ein", "Activado", "Attivo", "Ligado"},
    LauncherTranslation{"Off", "Désactivé", "Aus", "Desactivado", "Disattivato", "Desligado"},
    LauncherTranslation{"Enabled", "Activé", "Aktiviert", "Activado", "Attivato", "Ativado"},
    LauncherTranslation{"Disabled", "Désactivé", "Deaktiviert", "Desactivado", "Disattivato",
                        "Desativado"},
    LauncherTranslation{"Settings group", "Groupe de paramètres", "Einstellungsgruppe",
                        "Grupo de ajustes", "Gruppo di impostazioni", "Grupo de definições"},
    LauncherTranslation{"Dolphin setting", "Paramètre Dolphin", "Dolphin-Einstellung",
                        "Ajuste de Dolphin", "Impostazione Dolphin", "Definição do Dolphin"},
    LauncherTranslation{"Setting", "Paramètre", "Einstellung", "Ajuste", "Impostazione",
                        "Definição"},
    LauncherTranslation{"Global setting", "Paramètre global", "Globale Einstellung",
                        "Ajuste global", "Impostazione globale", "Definição global"},
    LauncherTranslation{"Global settings", "Paramètres globaux", "Globale Einstellungen",
                        "Ajustes globales", "Impostazioni globali", "Definições globais"},
    LauncherTranslation{"Per-game setting", "Paramètre par jeu", "Spieleinstellung",
                        "Ajuste por juego", "Impostazione per gioco", "Definição por jogo"},
    LauncherTranslation{"Per-game settings", "Paramètres par jeu", "Spieleinstellungen",
                        "Ajustes por juego", "Impostazioni per gioco", "Definições por jogo"},
    LauncherTranslation{"Management action", "Action de gestion", "Verwaltungsaktion",
                        "Acción de gestión", "Azione di gestione", "Ação de gestão"},
    LauncherTranslation{"Current: ", "Actuel : ", "Aktuell: ", "Actual: ", "Attuale: ", "Atual: "},
    LauncherTranslation{"Close", "Fermer", "Schließen", "Cerrar", "Chiudi", "Fechar"},
    LauncherTranslation{"Continue", "Continuer", "Weiter", "Continuar", "Continua", "Continuar"},
    LauncherTranslation{"General", "Général", "Allgemein", "General", "Generale", "Geral"},
    LauncherTranslation{"Library", "Bibliothèque", "Bibliothek", "Biblioteca", "Libreria",
                        "Biblioteca"},
    LauncherTranslation{"Game menu", "Menu du jeu", "Spielmenü", "Menú del juego", "Menu del gioco",
                        "Menu do jogo"},
    LauncherTranslation{"Preview unavailable", "Aperçu indisponible", "Vorschau nicht verfügbar",
                        "Vista previa no disponible", "Anteprima non disponibile",
                        "Pré-visualização indisponível"},
    LauncherTranslation{"Use icon", "Utiliser l'icône", "Symbol verwenden", "Usar icono",
                        "Usa icona", "Usar ícone"},
    LauncherTranslation{"Scanned recursively", "Analyse récursive", "Rekursiv durchsucht",
                        "Análisis recursivo", "Scansione ricorsiva", "Análise recursiva"},
    LauncherTranslation{"folder", "dossier", "Ordner", "carpeta", "cartella", "pasta"},
    LauncherTranslation{"folders", "dossiers", "Ordner", "carpetas", "cartelle", "pastas"},
    LauncherTranslation{"saved share", "partage enregistré", "gespeicherte Freigabe",
                        "recurso guardado", "condivisione salvata", "partilha guardada"},
    LauncherTranslation{"saved shares", "partages enregistrés", "gespeicherte Freigaben",
                        "recursos guardados", "condivisioni salvate", "partilhas guardadas"},
    LauncherTranslation{"(no icon)", "(aucune icône)", "(kein Symbol)", "(sin icono)",
                        "(nessuna icona)", "(sem ícone)"},
    LauncherTranslation{
        "Opens this group of Dolphin settings.", "Ouvre ce groupe de paramètres Dolphin.",
        "Öffnet diese Gruppe von Dolphin-Einstellungen.", "Abre este grupo de ajustes de Dolphin.",
        "Apre questo gruppo di impostazioni di Dolphin.",
        "Abre este grupo de definições do Dolphin."},
    LauncherTranslation{
        "Opens this Dolphin management action or a file-selection screen.",
        "Ouvre cette action de gestion Dolphin ou un écran de sélection de fichier.",
        "Öffnet diese Dolphin-Verwaltungsaktion oder eine Dateiauswahl.",
        "Abre esta acción de gestión de Dolphin o una pantalla de selección de archivos.",
        "Apre questa azione di gestione di Dolphin o una schermata di selezione file.",
        "Abre esta ação de gestão do Dolphin ou um ecrã de seleção de ficheiros."},
    LauncherTranslation{"Changes this Dolphin option. Keep the default value when troubleshooting "
                        "an unexpected game-specific problem.",
                        "Modifie cette option de Dolphin. Conservez la valeur par défaut lors du "
                        "diagnostic d'un problème inattendu propre à un jeu.",
                        "Ändert diese Dolphin-Option. Behalte bei der Fehlersuche nach einem "
                        "unerwarteten spielspezifischen Problem den Standardwert bei.",
                        "Cambia esta opción de Dolphin. Mantén el valor predeterminado al "
                        "diagnosticar un problema inesperado de un juego.",
                        "Modifica questa opzione di Dolphin. Mantieni il valore predefinito "
                        "durante la diagnosi di un problema imprevisto specifico del gioco.",
                        "Altera esta opção do Dolphin. Mantém o valor predefinido ao diagnosticar "
                        "um problema inesperado específico de um jogo."},
    LauncherTranslation{"Game settings", "Paramètres du jeu", "Spieleinstellungen",
                        "Ajustes del juego", "Impostazioni di gioco", "Definições do jogo"},
    LauncherTranslation{"Game emulation settings", "Émulation du jeu",
                        "Emulationseinstellungen des Spiels", "Emulación del juego",
                        "Emulazione del gioco", "Emulação do jogo"},
    LauncherTranslation{"Game advanced CPU & timing", "CPU et synchronisation avancés du jeu",
                        "Erweiterte CPU- und Timing-Einstellungen des Spiels",
                        "CPU y temporización avanzadas del juego",
                        "CPU e temporizzazione avanzate del gioco",
                        "CPU e temporização avançadas do jogo"},
    LauncherTranslation{"Game graphics settings", "Graphismes du jeu",
                        "Grafikeinstellungen des Spiels", "Gráficos del juego", "Grafica del gioco",
                        "Gráficos do jogo"},
    LauncherTranslation{"Game frame generation", "Génération d'images du jeu",
                        "Frame-Generierung des Spiels", "Generación de fotogramas del juego",
                        "Generazione fotogrammi del gioco", "Geração de fotogramas do jogo"},
    LauncherTranslation{"Game graphics enhancements", "Améliorations graphiques du jeu",
                        "Grafikverbesserungen des Spiels", "Mejoras gráficas del juego",
                        "Miglioramenti grafici del gioco", "Melhorias gráficas do jogo"},
    LauncherTranslation{"Game graphics hacks", "Hacks graphiques du jeu", "Grafik-Hacks des Spiels",
                        "Hacks gráficos del juego", "Hack grafici del gioco",
                        "Hacks gráficos do jogo"},
    LauncherTranslation{"Game audio", "Audio du jeu", "Audio des Spiels", "Audio del juego",
                        "Audio del gioco", "Áudio do jogo"},
    LauncherTranslation{"Game console settings", "Paramètres de console du jeu",
                        "Konsoleneinstellungen des Spiels", "Ajustes de consola del juego",
                        "Impostazioni console del gioco", "Definições de consola do jogo"},
    LauncherTranslation{"Game controllers", "Manettes du jeu", "Controller des Spiels",
                        "Mandos del juego", "Controller del gioco", "Comandos do jogo"},
    LauncherTranslation{"Graphics", "Graphismes", "Grafik", "Gráficos", "Grafica", "Gráficos"},
    LauncherTranslation{"Audio", "Audio", "Audio", "Audio", "Audio", "Áudio"},
    LauncherTranslation{"Patches / AR / Gecko / Riivolution",
                        "Correctifs / AR / Gecko / Riivolution",
                        "Patches / AR / Gecko / Riivolution", "Parches / AR / Gecko / Riivolution",
                        "Patch / AR / Gecko / Riivolution", "Patches / AR / Gecko / Riivolution"},
    LauncherTranslation{"Patches, cheats & Riivolution", "Correctifs, codes et Riivolution",
                        "Patches, Cheats & Riivolution", "Parches, trucos y Riivolution",
                        "Patch, trucchi e Riivolution", "Patches, batotas e Riivolution"},
    LauncherTranslation{"Launch", "Lancer", "Starten", "Iniciar", "Avvia", "Iniciar"},
    LauncherTranslation{"Rename game", "Renommer le jeu", "Spiel umbenennen",
                        "Cambiar nombre del juego", "Rinomina gioco", "Mudar nome do jogo"},
    LauncherTranslation{"Change cover (SteamGridDB)", "Changer la jaquette (SteamGridDB)",
                        "Cover ändern (SteamGridDB)", "Cambiar carátula (SteamGridDB)",
                        "Cambia copertina (SteamGridDB)", "Alterar capa (SteamGridDB)"},
    LauncherTranslation{"Download cover (SteamGridDB)", "Télécharger la jaquette (SteamGridDB)",
                        "Cover herunterladen (SteamGridDB)", "Descargar carátula (SteamGridDB)",
                        "Scarica copertina (SteamGridDB)", "Transferir capa (SteamGridDB)"},
    LauncherTranslation{"Cover settings", "Paramètres de la jaquette", "Cover-Einstellungen",
                        "Ajustes de la carátula", "Impostazioni copertina", "Definições da capa"},
    LauncherTranslation{"Download from SteamGridDB", "Télécharger depuis SteamGridDB",
                        "Von SteamGridDB herunterladen", "Descargar desde SteamGridDB",
                        "Scarica da SteamGridDB", "Transferir do SteamGridDB"},
    LauncherTranslation{"Import cover from file", "Importer une jaquette depuis un fichier",
                        "Cover aus Datei importieren", "Importar carátula desde un archivo",
                        "Importa copertina da file", "Importar capa de um ficheiro"},
    LauncherTranslation{"Remove custom cover", "Supprimer la jaquette personnalisée",
                        "Benutzerdefiniertes Cover entfernen", "Eliminar carátula personalizada",
                        "Rimuovi copertina personalizzata", "Remover capa personalizada"},
    LauncherTranslation{"Online artwork", "Illustration en ligne", "Online-Cover",
                        "Carátula en línea", "Copertina online", "Capa online"},
    LauncherTranslation{"Local image", "Image locale", "Lokales Bild", "Imagen local",
                        "Immagine locale", "Imagem local"},
    LauncherTranslation{"Restore game artwork", "Restaurer l'illustration du jeu",
                        "Spielgrafik wiederherstellen", "Restaurar ilustración del juego",
                        "Ripristina grafica del gioco", "Restaurar imagem do jogo"},
    LauncherTranslation{"Select local cover", "Sélectionner une jaquette locale",
                        "Lokales Cover auswählen", "Seleccionar una carátula local",
                        "Seleziona copertina locale", "Selecionar uma capa local"},
    LauncherTranslation{"Importing local cover", "Importation de la jaquette locale",
                        "Lokales Cover wird importiert", "Importando la carátula local",
                        "Importazione della copertina locale", "A importar a capa local"},
    LauncherTranslation{"Cover imported", "Jaquette importée", "Cover importiert",
                        "Carátula importada", "Copertina importata", "Capa importada"},
    LauncherTranslation{"Cover import failed", "Échec de l'importation de la jaquette",
                        "Cover-Import fehlgeschlagen", "Error al importar la carátula",
                        "Importazione della copertina non riuscita", "Falha ao importar a capa"},
    LauncherTranslation{"Cover removal failed", "Échec de la suppression de la jaquette",
                        "Cover konnte nicht entfernt werden", "Error al eliminar la carátula",
                        "Rimozione della copertina non riuscita", "Falha ao remover a capa"},
    LauncherTranslation{"Custom cover removed", "Jaquette personnalisée supprimée",
                        "Benutzerdefiniertes Cover entfernt", "Carátula personalizada eliminada",
                        "Copertina personalizzata rimossa", "Capa personalizada removida"},
    LauncherTranslation{"Remove custom cover?", "Supprimer la jaquette personnalisée ?",
                        "Benutzerdefiniertes Cover entfernen?",
                        "¿Eliminar la carátula personalizada?",
                        "Rimuovere la copertina personalizzata?", "Remover a capa personalizada?"},
    LauncherTranslation{"The downloaded or imported cover will be deleted.",
                        "La jaquette téléchargée ou importée sera supprimée.",
                        "Das heruntergeladene oder importierte Cover wird gelöscht.",
                        "La carátula descargada o importada se eliminará.",
                        "La copertina scaricata o importata verrà eliminata.",
                        "A capa transferida ou importada será eliminada."},
    LauncherTranslation{
        "Dolphin will use the game's embedded artwork when available.",
        "Dolphin utilisera l'illustration intégrée au jeu lorsqu'elle est disponible.",
        "Dolphin verwendet die im Spiel eingebettete Grafik, falls verfügbar.",
        "Dolphin usará la ilustración integrada del juego cuando esté disponible.",
        "Dolphin userà la grafica integrata nel gioco quando disponibile.",
        "O Dolphin usará a imagem incorporada no jogo quando estiver disponível."},
    LauncherTranslation{"Local artwork", "Illustration locale", "Lokale Grafik",
                        "Ilustración local", "Grafica locale", "Imagem local"},
    LauncherTranslation{"Artwork management", "Gestion des illustrations", "Cover-Verwaltung",
                        "Gestión de ilustraciones", "Gestione copertine", "Gestão de capas"},
    LauncherTranslation{
        "Searches SteamGridDB for this game and replaces its custom cover with the selected "
        "online artwork.",
        "Recherche ce jeu sur SteamGridDB et remplace sa jaquette personnalisée par "
        "l'illustration en ligne sélectionnée.",
        "Sucht dieses Spiel auf SteamGridDB und ersetzt sein benutzerdefiniertes Cover durch die "
        "ausgewählte Online-Grafik.",
        "Busca este juego en SteamGridDB y sustituye su carátula personalizada por la ilustración "
        "en línea seleccionada.",
        "Cerca questo gioco su SteamGridDB e sostituisce la copertina personalizzata con la "
        "grafica online selezionata.",
        "Procura este jogo no SteamGridDB e substitui a capa personalizada pela imagem online "
        "selecionada."},
    LauncherTranslation{
        "Imports a PNG, JPEG, WebP or BMP image from SD, USB or SMB storage and stores it as this "
        "game's custom cover.",
        "Importe une image PNG, JPEG, WebP ou BMP depuis un stockage SD, USB ou SMB et l'utilise "
        "comme jaquette personnalisée de ce jeu.",
        "Importiert ein PNG-, JPEG-, WebP- oder BMP-Bild von einem SD-, USB- oder SMB-Speicher "
        "und speichert es als benutzerdefiniertes Cover dieses Spiels.",
        "Importa una imagen PNG, JPEG, WebP o BMP desde un almacenamiento SD, USB o SMB y la "
        "guarda como carátula personalizada de este juego.",
        "Importa un'immagine PNG, JPEG, WebP o BMP da un archivio SD, USB o SMB e la salva come "
        "copertina personalizzata del gioco.",
        "Importa uma imagem PNG, JPEG, WebP ou BMP de um armazenamento SD, USB ou SMB e guarda-a "
        "como capa personalizada deste jogo."},
    LauncherTranslation{
        "Deletes this game's custom cover. Dolphin falls back to embedded game artwork when "
        "available.",
        "Supprime la jaquette personnalisée de ce jeu. Dolphin réutilise l'illustration intégrée "
        "au jeu lorsqu'elle est disponible.",
        "Löscht das benutzerdefinierte Cover dieses Spiels. Dolphin verwendet anschließend die "
        "eingebettete Spielgrafik, falls verfügbar.",
        "Elimina la carátula personalizada de este juego. Dolphin vuelve a usar la ilustración "
        "integrada cuando está disponible.",
        "Elimina la copertina personalizzata del gioco. Dolphin torna alla grafica integrata, se "
        "disponibile.",
        "Elimina a capa personalizada deste jogo. O Dolphin volta a usar a imagem incorporada, "
        "quando disponível."},
    LauncherTranslation{"The selected cover file is unavailable.",
                        "Le fichier de jaquette sélectionné est indisponible.",
                        "Die ausgewählte Cover-Datei ist nicht verfügbar.",
                        "El archivo de carátula seleccionado no está disponible.",
                        "Il file della copertina selezionato non è disponibile.",
                        "O ficheiro de capa selecionado não está disponível."},
    LauncherTranslation{"The selected cover file is too large.",
                        "Le fichier de jaquette sélectionné est trop volumineux.",
                        "Die ausgewählte Cover-Datei ist zu groß.",
                        "El archivo de carátula seleccionado es demasiado grande.",
                        "Il file della copertina selezionato è troppo grande.",
                        "O ficheiro de capa selecionado é demasiado grande."},
    LauncherTranslation{"Dolphin could not prepare the cover file safely.",
                        "Dolphin n'a pas pu préparer le fichier de jaquette en toute sécurité.",
                        "Dolphin konnte die Cover-Datei nicht sicher vorbereiten.",
                        "Dolphin no pudo preparar el archivo de carátula de forma segura.",
                        "Dolphin non ha potuto preparare il file della copertina in sicurezza.",
                        "O Dolphin não conseguiu preparar o ficheiro de capa em segurança."},
    LauncherTranslation{"The selected file is not a supported image.",
                        "Le fichier sélectionné n'est pas une image prise en charge.",
                        "Die ausgewählte Datei ist kein unterstütztes Bild.",
                        "El archivo seleccionado no es una imagen compatible.",
                        "Il file selezionato non è un'immagine supportata.",
                        "O ficheiro selecionado não é uma imagem suportada."},
    LauncherTranslation{"The selected image dimensions are too large.",
                        "Les dimensions de l'image sélectionnée sont trop grandes.",
                        "Die Abmessungen des ausgewählten Bildes sind zu groß.",
                        "Las dimensiones de la imagen seleccionada son demasiado grandes.",
                        "Le dimensioni dell'immagine selezionata sono troppo grandi.",
                        "As dimensões da imagem selecionada são demasiado grandes."},
    LauncherTranslation{"Dolphin could not convert the selected image to PNG.",
                        "Dolphin n'a pas pu convertir l'image sélectionnée en PNG.",
                        "Dolphin konnte das ausgewählte Bild nicht in PNG umwandeln.",
                        "Dolphin no pudo convertir la imagen seleccionada a PNG.",
                        "Dolphin non ha potuto convertire l'immagine selezionata in PNG.",
                        "O Dolphin não conseguiu converter a imagem selecionada para PNG."},
    LauncherTranslation{"Dolphin could not verify the converted cover.",
                        "Dolphin n'a pas pu vérifier la jaquette convertie.",
                        "Dolphin konnte das konvertierte Cover nicht überprüfen.",
                        "Dolphin no pudo verificar la carátula convertida.",
                        "Dolphin non ha potuto verificare la copertina convertita.",
                        "O Dolphin não conseguiu verificar a capa convertida."},
    LauncherTranslation{"Dolphin could not save the converted cover.",
                        "Dolphin n'a pas pu enregistrer la jaquette convertie.",
                        "Dolphin konnte das konvertierte Cover nicht speichern.",
                        "Dolphin no pudo guardar la carátula convertida.",
                        "Dolphin non ha potuto salvare la copertina convertita.",
                        "O Dolphin não conseguiu guardar a capa convertida."},
    LauncherTranslation{"Dolphin could not replace the current cover safely.",
                        "Dolphin n'a pas pu remplacer la jaquette actuelle en toute sécurité.",
                        "Dolphin konnte das aktuelle Cover nicht sicher ersetzen.",
                        "Dolphin no pudo sustituir la carátula actual de forma segura.",
                        "Dolphin non ha potuto sostituire la copertina attuale in sicurezza.",
                        "O Dolphin não conseguiu substituir a capa atual em segurança."},
    LauncherTranslation{"The selected cover could not be imported safely.",
                        "La jaquette sélectionnée n'a pas pu être importée en toute sécurité.",
                        "Das ausgewählte Cover konnte nicht sicher importiert werden.",
                        "La carátula seleccionada no pudo importarse de forma segura.",
                        "La copertina selezionata non ha potuto essere importata in sicurezza.",
                        "Não foi possível importar a capa selecionada em segurança."},
    LauncherTranslation{"Create HOME shortcut", "Créer un raccourci HOME",
                        "HOME-Verknüpfung erstellen", "Crear acceso directo en HOME",
                        "Crea collegamento HOME", "Criar atalho no HOME"},
    LauncherTranslation{"Name", "Nom", "Name", "Nombre", "Nome", "Nome"},
    LauncherTranslation{"Author / Version", "Auteur / Version", "Autor / Version",
                        "Autor / Versión", "Autore / Versione", "Autor / Versão"},
    LauncherTranslation{"Create shortcut", "Créer le raccourci", "Verknüpfung erstellen",
                        "Crear acceso directo", "Crea collegamento", "Criar atalho"},
    LauncherTranslation{"Pick an icon first", "Choisissez d'abord une icône",
                        "Wähle zuerst ein Symbol", "Elige primero un icono",
                        "Scegli prima un'icona", "Escolha primeiro um ícone"},
    LauncherTranslation{"Shortcut name", "Nom du raccourci", "Name der Verknüpfung",
                        "Nombre del acceso directo", "Nome del collegamento", "Nome do atalho"},
    LauncherTranslation{"Creating HOME shortcut", "Création du raccourci HOME",
                        "HOME-Verknüpfung wird erstellt", "Creando acceso directo en HOME",
                        "Creazione del collegamento HOME", "A criar atalho no HOME"},
    LauncherTranslation{"HOME shortcut installed", "Raccourci HOME installé",
                        "HOME-Verknüpfung installiert", "Acceso directo en HOME instalado",
                        "Collegamento HOME installato", "Atalho no HOME instalado"},
    LauncherTranslation{"Shortcut failed", "Échec du raccourci", "Verknüpfung fehlgeschlagen",
                        "Error al crear el acceso directo",
                        "Creazione del collegamento non riuscita", "Falha ao criar o atalho"},
    LauncherTranslation{"Manage installed content", "Gérer le contenu installé",
                        "Installierte Inhalte verwalten", "Gestionar contenido instalado",
                        "Gestisci contenuti installati", "Gerir conteúdo instalado"},
    LauncherTranslation{"Clear shader caches", "Effacer les caches de shaders",
                        "Shader-Caches leeren", "Borrar cachés de sombreadores",
                        "Svuota cache shader", "Limpar caches de shaders"},
    LauncherTranslation{"Clear game settings", "Effacer les paramètres du jeu",
                        "Spieleinstellungen löschen", "Borrar ajustes del juego",
                        "Cancella impostazioni di gioco", "Limpar definições do jogo"},
    LauncherTranslation{
        "Uninstall WAD (keep save)", "Désinstaller le WAD (garder la sauvegarde)",
        "WAD deinstallieren (Spielstand behalten)", "Desinstalar WAD (conservar partida)",
        "Disinstalla WAD (mantieni salvataggio)", "Desinstalar WAD (manter gravação)"},
    LauncherTranslation{"NO COVER", "AUCUNE JAQUETTE", "KEIN COVER", "SIN CARÁTULA",
                        "NESSUNA COPERTINA", "SEM CAPA"},
    LauncherTranslation{"Game ID unavailable", "ID du jeu indisponible", "Spiel-ID nicht verfügbar",
                        "ID del juego no disponible", "ID gioco non disponibile",
                        "ID do jogo indisponível"},
    LauncherTranslation{"Unknown installation error", "Erreur d'installation inconnue",
                        "Unbekannter Installationsfehler", "Error de instalación desconocido",
                        "Errore di installazione sconosciuto", "Erro de instalação desconhecido"},
    LauncherTranslation{
        "Accurate CPU write-back cache", "Cache d'écriture différée CPU précis",
        "Präziser CPU-Rückschreibcache", "Caché de escritura diferida de CPU precisa",
        "Cache write-back CPU accurata", "Cache de escrita diferida da CPU precisa"},
    LauncherTranslation{"Active profile", "Profil actif", "Aktives Profil", "Perfil activo",
                        "Profilo attivo", "Perfil ativo"},
    LauncherTranslation{"Advanced CPU & timing", "CPU et synchronisation avancés",
                        "Erweiterte CPU- und Timing-Einstellungen", "CPU y temporización avanzadas",
                        "CPU e temporizzazione avanzate", "CPU e temporização avançadas"},
    LauncherTranslation{"Audio buffer size", "Taille du tampon audio", "Audiopuffergröße",
                        "Tamaño del búfer de audio", "Dimensione buffer audio",
                        "Tamanho do buffer de áudio"},
    LauncherTranslation{"Audio latency", "Latence audio", "Audiolatenz", "Latencia de audio",
                        "Latenza audio", "Latência de áudio"},
    LauncherTranslation{"Auto-calibration", "Étalonnage automatique", "Automatische Kalibrierung",
                        "Calibración automática", "Calibrazione automatica",
                        "Calibração automática"},
    LauncherTranslation{
        "Automatically sync SD folder", "Synchroniser automatiquement le dossier SD",
        "SD-Ordner automatisch synchronisieren", "Sincronizar automáticamente la carpeta SD",
        "Sincronizza automaticamente la cartella SD", "Sincronizar automaticamente a pasta SD"},
    LauncherTranslation{"C-Stick dead zone", "Zone morte du stick C", "C-Stick-Totzone",
                        "Zona muerta del stick C", "Zona morta C-Stick", "Zona morta do C-Stick"},
    LauncherTranslation{"Calibration guide", "Guide d'étalonnage", "Kalibrierungsanleitung",
                        "Guía de calibración", "Guida alla calibrazione", "Guia de calibração"},
    LauncherTranslation{"Cheat engine", "Moteur de triche", "Cheat-Engine", "Motor de trucos",
                        "Motore trucchi", "Motor de batotas"},
    LauncherTranslation{"Control Stick dead zone", "Zone morte du stick principal",
                        "Control-Stick-Totzone", "Zona muerta del stick de control",
                        "Zona morta stick di controllo", "Zona morta do stick de controlo"},
    LauncherTranslation{"CPU clock percentage", "Pourcentage de fréquence CPU",
                        "CPU-Takt in Prozent", "Porcentaje de reloj de CPU",
                        "Percentuale clock CPU", "Percentagem do relógio da CPU"},
    LauncherTranslation{"CPU engine", "Moteur CPU", "CPU-Engine", "Motor de CPU", "Motore CPU",
                        "Motor da CPU"},
    LauncherTranslation{"Crop to aspect ratio", "Rogner selon le format d'image",
                        "Auf Seitenverhältnis zuschneiden", "Recortar a la relación de aspecto",
                        "Ritaglia in base alle proporzioni", "Recortar para a proporção"},
    LauncherTranslation{"Custom display gamma", "Gamma d'affichage personnalisé",
                        "Benutzerdefiniertes Display-Gamma", "Gamma de pantalla personalizado",
                        "Gamma schermo personalizzata", "Gama de ecrã personalizada"},
    LauncherTranslation{
        "Deferred EFB-access invalidation", "Invalidation différée des accès EFB",
        "Verzögerte EFB-Zugriffsinvalidierung", "Invalidación diferida del acceso EFB",
        "Invalidazione differita accesso EFB", "Invalidação diferida do acesso EFB"},
    LauncherTranslation{"Display gamma", "Gamma d'affichage", "Display-Gamma", "Gamma de pantalla",
                        "Gamma schermo", "Gama do ecrã"},
    LauncherTranslation{"Download Gecko codes", "Télécharger les codes Gecko",
                        "Gecko-Codes herunterladen", "Descargar códigos Gecko",
                        "Scarica codici Gecko", "Transferir códigos Gecko"},
    LauncherTranslation{"DSP emulation", "Émulation DSP", "DSP-Emulation", "Emulación DSP",
                        "Emulazione DSP", "Emulação DSP"},
    LauncherTranslation{"Dual Core", "Dual Core", "Dual Core", "Dual Core", "Dual Core",
                        "Dual Core"},
    LauncherTranslation{"Emulated CPU clock override", "Remplacement de fréquence du CPU émulé",
                        "Emulierten CPU-Takt überschreiben", "Anulación del reloj de CPU emulada",
                        "Override clock CPU emulata", "Substituição do relógio da CPU emulada"},
    LauncherTranslation{"Emulated device", "Périphérique émulé", "Emuliertes Gerät",
                        "Dispositivo emulado", "Dispositivo emulato", "Dispositivo emulado"},
    LauncherTranslation{"Enable Wii Remote rumble", "Activer les vibrations de la télécommande Wii",
                        "Wii-Fernbedienungs-Vibration aktivieren",
                        "Activar vibración del mando de Wii", "Abilita vibrazione telecomando Wii",
                        "Ativar vibração do Comando Wii"},
    LauncherTranslation{
        "Enable Wii Remote speaker", "Activer le haut-parleur de la télécommande Wii",
        "Wii-Fernbedienungslautsprecher aktivieren", "Activar altavoz del mando de Wii",
        "Abilita altoparlante telecomando Wii", "Ativar altifalante do Comando Wii"},
    LauncherTranslation{"Extension mapping", "Mappage de l'extension", "Erweiterungsbelegung",
                        "Asignación de extensión", "Mappatura estensione",
                        "Mapeamento da extensão"},
    LauncherTranslation{"Extension stick dead zone", "Zone morte du stick de l'extension",
                        "Totzone des Erweiterungssticks", "Zona muerta del stick de extensión",
                        "Zona morta stick estensione", "Zona morta do stick da extensão"},
    LauncherTranslation{"Fast disc speed", "Vitesse de disque rapide",
                        "Schnelle Laufwerksgeschwindigkeit", "Velocidad de disco rápida",
                        "Velocità disco rapida", "Velocidade rápida do disco"},
    LauncherTranslation{"Flow resolution", "Résolution du flux", "Flow-Auflösung",
                        "Resolución de flujo", "Risoluzione flusso", "Resolução do fluxo"},
    LauncherTranslation{"Full resolution per eye", "Résolution complète par œil",
                        "Volle Auflösung pro Auge", "Resolución completa por ojo",
                        "Risoluzione completa per occhio", "Resolução total por olho"},
    LauncherTranslation{"Game color space", "Espace colorimétrique du jeu", "Farbraum des Spiels",
                        "Espacio de color del juego", "Spazio colore del gioco",
                        "Espaço de cor do jogo"},
    LauncherTranslation{"GameCube language", "Langue GameCube", "GameCube-Sprache",
                        "Idioma de GameCube", "Lingua GameCube", "Idioma da GameCube"},
    LauncherTranslation{"GameCube Slot A / B", "Slot GameCube A / B", "GameCube-Steckplatz A / B",
                        "Ranura GameCube A / B", "Slot GameCube A / B", "Ranhura GameCube A / B"},
    LauncherTranslation{"GBA cartridge path", "Chemin de la cartouche GBA", "Pfad zum GBA-Modul",
                        "Ruta del cartucho GBA", "Percorso cartuccia GBA",
                        "Caminho do cartucho GBA"},
    LauncherTranslation{"GCI folder path", "Chemin du dossier GCI", "Pfad zum GCI-Ordner",
                        "Ruta de la carpeta GCI", "Percorso cartella GCI", "Caminho da pasta GCI"},
    LauncherTranslation{"Gyro dead zone", "Zone morte du gyroscope", "Gyro-Totzone",
                        "Zona muerta del giroscopio", "Zona morta giroscopio",
                        "Zona morta do giroscópio"},
    LauncherTranslation{"Gyro pointer", "Pointeur gyroscopique", "Gyro-Zeiger",
                        "Puntero giroscópico", "Puntatore giroscopico", "Ponteiro giroscópico"},
    LauncherTranslation{"HDR paper white", "Blanc de référence HDR", "HDR-Papierweiß",
                        "Blanco de papel HDR", "Bianco carta HDR", "Branco de papel HDR"},
    LauncherTranslation{"Ignore EFB format changes", "Ignorer les changements de format EFB",
                        "EFB-Formatänderungen ignorieren", "Ignorar cambios de formato EFB",
                        "Ignora modifiche formato EFB", "Ignorar alterações de formato EFB"},
    LauncherTranslation{"Interactive mapping", "Mappage interactif", "Interaktive Belegung",
                        "Asignación interactiva", "Mappatura interattiva", "Mapeamento interativo"},
    LauncherTranslation{"IR relative input", "Entrée IR relative", "Relative IR-Eingabe",
                        "Entrada IR relativa", "Input IR relativo", "Entrada IR relativa"},
    LauncherTranslation{"IR sensitivity", "Sensibilité IR", "IR-Empfindlichkeit", "Sensibilidad IR",
                        "Sensibilità IR", "Sensibilidade IR"},
    LauncherTranslation{"IR total pitch", "Inclinaison IR totale", "Gesamte IR-Neigung",
                        "Inclinación total IR", "Pitch totale IR", "Inclinação total IR"},
    LauncherTranslation{"IR total yaw", "Lacet IR total", "Gesamter IR-Gierwinkel",
                        "Guiñada total IR", "Imbardata totale IR", "Guinada total IR"},
    LauncherTranslation{"Joy-Con layout", "Disposition des Joy-Con", "Joy-Con-Layout",
                        "Disposición de los Joy-Con", "Layout Joy-Con", "Disposição dos Joy-Con"},
    LauncherTranslation{"Riivolution XML", "XML Riivolution", "Riivolution-XML",
                        "XML de Riivolution", "XML Riivolution", "XML do Riivolution"},
    LauncherTranslation{"Gecko codes", "Codes Gecko", "Gecko-Codes", "Códigos Gecko",
                        "Codici Gecko", "Códigos Gecko"},
    LauncherTranslation{"Cheat codes", "Codes de triche", "Cheat-Codes", "Códigos de trucos",
                        "Codici cheat", "Códigos de batota"},
    LauncherTranslation{"Launcher", "Launcher", "Launcher", "Launcher", "Launcher", "Launcher"},
    LauncherTranslation{"Load profile", "Charger le profil", "Profil laden", "Cargar perfil",
                        "Carica profilo", "Carregar perfil"},
    LauncherTranslation{"Lossless.dll", "Lossless.dll", "Lossless.dll", "Lossless.dll",
                        "Lossless.dll", "Lossless.dll"},
    LauncherTranslation{LSFG_LABEL, LSFG_LABEL, LSFG_LABEL, LSFG_LABEL, LSFG_LABEL, LSFG_LABEL},
    LauncherTranslation{"Loading " DEKO3D_DISPLAY_NAME, "Chargement de " DEKO3D_DISPLAY_NAME,
                        DEKO3D_DISPLAY_NAME " wird geladen", "Cargando " DEKO3D_DISPLAY_NAME,
                        "Caricamento " DEKO3D_DISPLAY_NAME, "A carregar " DEKO3D_DISPLAY_NAME},
    LauncherTranslation{"Memory card path", "Chemin de la carte mémoire", "Speicherkartenpfad",
                        "Ruta de la tarjeta de memoria", "Percorso scheda di memoria",
                        "Caminho do cartão de memória"},
    LauncherTranslation{"MMU emulation", "Émulation MMU", "MMU-Emulation", "Emulación MMU",
                        "Emulazione MMU", "Emulação MMU"},
    LauncherTranslation{"Motion & pointer", "Mouvement et pointeur", "Bewegung & Zeiger",
                        "Movimiento y puntero", "Movimento e puntatore", "Movimento e ponteiro"},
    LauncherTranslation{"PAL60", "PAL60", "PAL60", "PAL60", "PAL60", "PAL60"},
    LauncherTranslation{"Performance mode", "Mode performance", "Leistungsmodus",
                        "Modo de rendimiento", "Modalità prestazioni", "Modo de desempenho"},
    LauncherTranslation{"120 Hz Docked Mode", "Mode station 120 Hz", "120-Hz-Stationsmodus",
                        "Modo base a 120 Hz", "Modalità base a 120 Hz", "Modo base a 120 Hz"},
    LauncherTranslation{"Pointer recenter", "Recentrer le pointeur", "Zeiger neu zentrieren",
                        "Recentrar puntero", "Ricentra puntatore", "Recentrar ponteiro"},
    LauncherTranslation{"Pointer sensitivity", "Sensibilité du pointeur", "Zeigerempfindlichkeit",
                        "Sensibilidad del puntero", "Sensibilità puntatore",
                        "Sensibilidade do ponteiro"},
    LauncherTranslation{"Preserve pitch", "Conserver la hauteur", "Tonhöhe beibehalten",
                        "Conservar tono", "Mantieni tonalità", "Preservar tom"},
    LauncherTranslation{"Profiles", "Profils", "Profile", "Perfiles", "Profili", "Perfis"},
    LauncherTranslation{"Progressive scan", "Balayage progressif", "Progressive Abtastung",
                        "Escaneo progresivo", "Scansione progressiva", "Varrimento progressivo"},
    LauncherTranslation{"Reset game mapping", "Réinitialiser le mappage du jeu",
                        "Spielbelegung zurücksetzen", "Restablecer asignación del juego",
                        "Ripristina mappatura del gioco", "Repor mapeamento do jogo"},
    LauncherTranslation{"Reset Switch defaults", "Réinitialiser les valeurs Switch par défaut",
                        "Switch-Standardwerte wiederherstellen", "Restablecer valores de Switch",
                        "Ripristina valori predefiniti Switch", "Repor predefinições da Switch"},
    LauncherTranslation{"RetroAchievements", "RetroAchievements", "RetroAchievements",
                        "RetroAchievements", "RetroAchievements", "RetroAchievements"},
    LauncherTranslation{
        "Right-stick pointer dead zone", "Zone morte du pointeur au stick droit",
        "Totzone des rechten Zeiger-Sticks", "Zona muerta del puntero con stick derecho",
        "Zona morta puntatore stick destro", "Zona morta do ponteiro no stick direito"},
    LauncherTranslation{"Rumble strength", "Intensité des vibrations", "Vibrationsstärke",
                        "Intensidad de vibración", "Intensità vibrazione",
                        "Intensidade da vibração"},
    LauncherTranslation{"Save as profile", "Enregistrer comme profil", "Als Profil speichern",
                        "Guardar como perfil", "Salva come profilo", "Guardar como perfil"},
    LauncherTranslation{"SD card file size", "Taille du fichier de carte SD",
                        "Dateigröße der SD-Karte", "Tamaño del archivo de tarjeta SD",
                        "Dimensione file scheda SD", "Tamanho do ficheiro do cartão SD"},
    LauncherTranslation{"SD card image path", "Chemin de l'image de carte SD",
                        "Pfad zum SD-Kartenabbild", "Ruta de la imagen de tarjeta SD",
                        "Percorso immagine scheda SD", "Caminho da imagem do cartão SD"},
    LauncherTranslation{"SD sync folder", "Dossier de synchronisation SD",
                        "SD-Synchronisierungsordner", "Carpeta de sincronización SD",
                        "Cartella sincronizzazione SD", "Pasta de sincronização SD"},
    LauncherTranslation{"Default ISO", "ISO par défaut", "Standard-ISO", "ISO predeterminada",
                        "ISO predefinita", "ISO predefinida", "默认镜像", "預設的 ISO"},
    LauncherTranslation{"Set as default ISO", "Définir comme ISO par défaut",
                        "Als Standard-ISO festlegen", "Establecer como ISO predeterminada",
                        "Imposta come ISO predefinita", "Definir como ISO predefinida",
                        "设置为默认镜像", "設為預設的 ISO"},
    LauncherTranslation{"Remove as default ISO", "Ne plus utiliser comme ISO par défaut",
                        "Nicht mehr als Standard-ISO verwenden", "Quitar como ISO predeterminada",
                        "Rimuovi come ISO predefinita", "Remover como ISO predefinida",
                        "取消默认镜像", "取消預設的 ISO"},
    LauncherTranslation{"Choose a disc image", "Choisir une image disque", "Disc-Image auswählen",
                        "Elegir una imagen de disco", "Scegli un'immagine disco",
                        "Escolher uma imagem de disco", "选择光盘镜像", "選擇光碟映像檔"},
    LauncherTranslation{"Default ISO set", "ISO par défaut définie", "Standard-ISO festgelegt",
                        "ISO predeterminada establecida", "ISO predefinita impostata",
                        "ISO predefinida definida", "已设置默认镜像", "已設定預設的 ISO"},
    LauncherTranslation{"Default ISO removed", "ISO par défaut retirée", "Standard-ISO entfernt",
                        "ISO predeterminada quitada", "ISO predefinita rimossa",
                        "ISO predefinida removida", "已取消默认镜像", "已取消預設的 ISO"},
    LauncherTranslation{
        "The disc in the drive when an ELF, DOL or WAD starts. Mods that start from an ELF read the "
        "original game from it.",
        "Le disque présent dans le lecteur au lancement d'un ELF, d'un DOL ou d'un WAD. Les mods "
        "lancés depuis un ELF y lisent le jeu d'origine.",
        "Die Disc, die beim Start einer ELF-, DOL- oder WAD-Datei im Laufwerk liegt. Mods, die aus "
        "einer ELF-Datei starten, lesen das Originalspiel davon.",
        "El disco que hay en la unidad al iniciar un ELF, DOL o WAD. Los mods que se inician desde "
        "un ELF leen de él el juego original.",
        "Il disco presente nel lettore all'avvio di un ELF, DOL o WAD. Le mod avviate da un ELF vi "
        "leggono il gioco originale.",
        "O disco que está na unidade quando um ELF, DOL ou WAD inicia. Os mods que iniciam a partir "
        "de um ELF leem nele o jogo original.",
        "启动 ELF、DOL 或 WAD 时光驱中的光盘。从 ELF 启动的模组会从中读取原版游戏。",
        "啟動 ELF、DOL 或 WAD 時光碟機中的光碟。從 ELF 啟動的模組會從中讀取原版遊戲。"},
    LauncherTranslation{"Sensor bar position", "Position de la barre de capteurs",
                        "Position der Sensorleiste", "Posición de la barra de sensores",
                        "Posizione barra sensore", "Posição da barra de sensores"},
    LauncherTranslation{"Skip GameCube Main Menu", "Ignorer le menu principal GameCube",
                        "GameCube-Hauptmenü überspringen", "Omitir menú principal de GameCube",
                        "Salta menu principale GameCube", "Ignorar menu principal da GameCube"},
    LauncherTranslation{"Sound mode", "Mode audio", "Sound-Modus", "Modo de sonido",
                        "Modalità audio", "Modo de som"},
    LauncherTranslation{"SteamGridDB API key", "Clé API SteamGridDB", "SteamGridDB-API-Schlüssel",
                        "Clave API de SteamGridDB", "Chiave API SteamGridDB",
                        "Chave API do SteamGridDB"},
    LauncherTranslation{"Stereoscopic convergence", "Convergence stéréoscopique",
                        "Stereoskopische Konvergenz", "Convergencia estereoscópica",
                        "Convergenza stereoscopica", "Convergência estereoscópica"},
    LauncherTranslation{"Stereoscopic depth", "Profondeur stéréoscopique", "Stereoskopische Tiefe",
                        "Profundidad estereoscópica", "Profondità stereoscopica",
                        "Profundidade estereoscópica"},
    LauncherTranslation{"Swap stereo eyes", "Inverser les yeux stéréo", "Stereo-Augen vertauschen",
                        "Intercambiar ojos estéreo", "Scambia occhi stereo",
                        "Trocar olhos estéreo"},
    LauncherTranslation{"Switch player", "Joueur Switch", "Switch-Spieler", "Jugador de Switch",
                        "Giocatore Switch", "Jogador da Switch"},
    LauncherTranslation{"Trigger dead zone", "Zone morte des gâchettes", "Trigger-Totzone",
                        "Zona muerta de gatillos", "Zona morta grilletti",
                        "Zona morta dos gatilhos"},
    LauncherTranslation{"Use global mapping", "Utiliser le mappage global",
                        "Globale Belegung verwenden", "Usar asignación global",
                        "Usa mappatura globale", "Usar mapeamento global"},
    LauncherTranslation{"VBI frequency percentage", "Pourcentage de fréquence VBI",
                        "VBI-Frequenz in Prozent", "Porcentaje de frecuencia VBI",
                        "Percentuale frequenza VBI", "Percentagem da frequência VBI"},
    LauncherTranslation{"Video backend", "Backend vidéo", "Grafik-Backend", "Backend de vídeo",
                        "Backend video", "Backend de vídeo"},
    LauncherTranslation{"VSync", "VSync", "VSync", "VSync", "VSync", "VSync"},
    LauncherTranslation{
        "Wait for shaders before starting", "Attendre les shaders avant le démarrage",
        "Vor dem Start auf Shader warten", "Esperar a los sombreadores antes de iniciar",
        "Attendi gli shader prima dell'avvio", "Aguardar pelos shaders antes de iniciar"},
    LauncherTranslation{"Wii language", "Langue Wii", "Wii-Sprache", "Idioma de Wii", "Lingua Wii",
                        "Idioma da Wii"},
    LauncherTranslation{"Wii Remote mapping", "Mappage de la télécommande Wii",
                        "Wii-Fernbedienungsbelegung", "Asignación del mando de Wii",
                        "Mappatura telecomando Wii", "Mapeamento do Comando Wii"},
    LauncherTranslation{
        "Wii Remote speaker volume", "Volume du haut-parleur de la télécommande Wii",
        "Lautstärke des Wii-Fernbedienungslautsprechers", "Volumen del altavoz del mando de Wii",
        "Volume altoparlante telecomando Wii", "Volume do altifalante do Comando Wii"},
    LauncherTranslation{"Wii system settings", "Paramètres système Wii", "Wii-Systemeinstellungen",
                        "Ajustes del sistema Wii", "Impostazioni di sistema Wii",
                        "Definições do sistema Wii"},
    LauncherTranslation{"Wii widescreen", "Wii en écran large", "Wii-Breitbild",
                        "Pantalla panorámica de Wii", "Schermo panoramico Wii",
                        "Ecrã panorâmico da Wii"},
    LauncherTranslation{"This game", "Ce jeu", "Dieses Spiel", "Este juego", "Questo gioco",
                        "Este jogo", "此游戏", "此遊戲"},
    LauncherTranslation{"Cancel", "Annuler", "Abbrechen", "Cancelar", "Annulla", "Cancelar", "取消",
                        "取消"},
    LauncherTranslation{"Replace", "Remplacer", "Ersetzen", "Reemplazar", "Sostituisci",
                        "Substituir", "替换", "取代"},
    LauncherTranslation{"Edit", "Modifier", "Bearbeiten", "Editar", "Modifica", "Editar", "编辑",
                        "編輯"},
    LauncherTranslation{"Copy", "Copier", "Kopieren", "Copiar", "Copia", "Copiar", "复制", "複製"},
    LauncherTranslation{"Move", "Déplacer", "Verschieben", "Mover", "Sposta", "Mover", "移动",
                        "移動"},
    LauncherTranslation{"Rename", "Renommer", "Umbenennen", "Renombrar", "Rinomina", "Mudar o nome",
                        "重命名", "重新命名"},
    LauncherTranslation{"Paste here", "Coller ici", "Hier einfügen", "Pegar aquí", "Incolla qui",
                        "Colar aqui", "粘贴到此处", "貼到此處"},
    LauncherTranslation{"Use this folder", "Utiliser ce dossier", "Diesen Ordner verwenden",
                        "Usar esta carpeta", "Usa questa cartella", "Usar esta pasta",
                        "使用此文件夹", "使用此資料夾"},
    LauncherTranslation{"Parent folder", "Dossier parent", "Übergeordneter Ordner",
                        "Carpeta superior", "Cartella superiore", "Pasta superior", "上级文件夹",
                        "上層資料夾"},
    LauncherTranslation{"SD card", "Carte SD", "SD-Karte", "Tarjeta SD", "Scheda SD", "Cartão SD",
                        "SD 卡", "SD 卡"},
    LauncherTranslation{"Locations", "Emplacements", "Speicherorte", "Ubicaciones", "Posizioni",
                        "Localizações", "位置", "位置"},
    LauncherTranslation{"Add game folder", "Ajouter un dossier de jeux", "Spieleordner hinzufügen",
                        "Añadir carpeta de juegos", "Aggiungi cartella giochi",
                        "Adicionar pasta de jogos", "添加游戏文件夹", "新增遊戲資料夾"},
    LauncherTranslation{"Change folder", "Changer de dossier", "Ordner ändern", "Cambiar carpeta",
                        "Cambia cartella", "Alterar pasta", "更改文件夹", "變更資料夾"},
    LauncherTranslation{"Move up", "Monter", "Nach oben", "Subir", "Sposta su", "Mover para cima",
                        "上移", "上移"},
    LauncherTranslation{"Move down", "Descendre", "Nach unten", "Bajar", "Sposta giù",
                        "Mover para baixo", "下移", "下移"},
    LauncherTranslation{"Add SMB share", "Ajouter un partage SMB", "SMB-Freigabe hinzufügen",
                        "Añadir recurso SMB", "Aggiungi condivisione SMB", "Adicionar partilha SMB",
                        "添加 SMB 共享", "新增 SMB 共用"},
    LauncherTranslation{"Add SMB network share", "Ajouter un partage réseau SMB",
                        "SMB-Netzwerkfreigabe hinzufügen", "Añadir recurso de red SMB",
                        "Aggiungi condivisione di rete SMB", "Adicionar partilha de rede SMB",
                        "添加 SMB 网络共享", "新增 SMB 網路共用"},
    LauncherTranslation{"Edit SMB network share", "Modifier le partage réseau SMB",
                        "SMB-Netzwerkfreigabe bearbeiten", "Editar recurso de red SMB",
                        "Modifica condivisione di rete SMB", "Editar partilha de rede SMB",
                        "编辑 SMB 网络共享", "編輯 SMB 網路共用"},
    LauncherTranslation{"Connected", "Connecté", "Verbunden", "Conectado", "Connesso", "Ligado",
                        "已连接", "已連線"},
    LauncherTranslation{"Disconnected", "Déconnecté", "Getrennt", "Desconectado", "Disconnesso",
                        "Desligado", "已断开", "已中斷連線"},
    LauncherTranslation{"Disconnected - auto", "Déconnecté - auto", "Getrennt - automatisch",
                        "Desconectado - auto", "Disconnesso - auto", "Desligado - auto",
                        "已断开 - 自动", "已中斷連線 - 自動"},
    LauncherTranslation{"Disconnect", "Déconnecter", "Trennen", "Desconectar", "Disconnetti",
                        "Desligar", "断开", "中斷連線"},
    LauncherTranslation{"Toggle connect at startup", "Connexion au démarrage oui/non",
                        "Beim Start verbinden umschalten", "Activar o no la conexión al inicio",
                        "Connessione all'avvio sì/no", "Ligar no arranque sim/não",
                        "切换启动时连接", "切換啟動時連線"},
    LauncherTranslation{"Connect and save", "Connecter et enregistrer", "Verbinden und speichern",
                        "Conectar y guardar", "Connetti e salva", "Ligar e guardar", "连接并保存",
                        "連線並儲存"},
    LauncherTranslation{"Save changes", "Enregistrer les modifications", "Änderungen speichern",
                        "Guardar cambios", "Salva modifiche", "Guardar alterações", "保存更改",
                        "儲存變更"},
    LauncherTranslation{"Display name", "Nom affiché", "Anzeigename", "Nombre visible",
                        "Nome visualizzato", "Nome apresentado", "显示名称", "顯示名稱"},
    LauncherTranslation{"Server / IP address", "Serveur / adresse IP", "Server / IP-Adresse",
                        "Servidor / dirección IP", "Server / indirizzo IP",
                        "Servidor / endereço IP", "服务器 / IP 地址", "伺服器 / IP 位址"},
    LauncherTranslation{"Shared folder", "Dossier partagé", "Freigegebener Ordner",
                        "Carpeta compartida", "Cartella condivisa", "Pasta partilhada",
                        "共享文件夹", "共用資料夾"},
    LauncherTranslation{"Username", "Nom d'utilisateur", "Benutzername", "Usuario", "Nome utente",
                        "Nome de utilizador", "用户名", "使用者名稱"},
    LauncherTranslation{"Password", "Mot de passe", "Passwort", "Contraseña", "Password",
                        "Palavra-passe", "密码", "密碼"},
    LauncherTranslation{"Workgroup", "Groupe de travail", "Arbeitsgruppe", "Grupo de trabajo",
                        "Gruppo di lavoro", "Grupo de trabalho", "工作组", "工作群組"},
    LauncherTranslation{"Connect at startup", "Connecter au démarrage", "Beim Start verbinden",
                        "Conectar al inicio", "Connetti all'avvio", "Ligar no arranque",
                        "启动时连接", "啟動時連線"},
    LauncherTranslation{"Not set", "Non défini", "Nicht festgelegt", "Sin definir", "Non impostato",
                        "Não definido", "未设置", "未設定"},
    LauncherTranslation{"Guest", "Invité", "Gast", "Invitado", "Ospite", "Convidado", "访客",
                        "訪客"},
    LauncherTranslation{"Optional", "Facultatif", "Optional", "Opcional", "Facoltativo", "Opcional",
                        "可选", "選填"},
    LauncherTranslation{
        "The host name or IP of your SMB server.", "Le nom ou l'adresse IP de votre serveur SMB.",
        "Der Hostname oder die IP deines SMB-Servers.", "El nombre o la IP de tu servidor SMB.",
        "Il nome host o l'IP del tuo server SMB.", "O nome ou o IP do teu servidor SMB.",
        "SMB 服务器的主机名或 IP。", "SMB 伺服器的主機名稱或 IP。"},
    LauncherTranslation{"The share name and optional folder path.",
                        "Le nom du partage et, si besoin, le chemin d'un dossier.",
                        "Der Freigabename und optional ein Ordnerpfad.",
                        "El nombre del recurso y, si quieres, la ruta de una carpeta.",
                        "Il nome della condivisione ed eventualmente il percorso di una cartella.",
                        "O nome da partilha e, se quiseres, o caminho de uma pasta.",
                        "共享名称以及可选的文件夹路径。", "共用名稱以及選填的資料夾路徑。"},
    LauncherTranslation{"Leave blank when the share allows guests.",
                        "Laissez vide si le partage accepte les invités.",
                        "Leer lassen, wenn die Freigabe Gäste erlaubt.",
                        "Déjalo vacío si el recurso admite invitados.",
                        "Lascia vuoto se la condivisione accetta ospiti.",
                        "Deixa em branco se a partilha aceitar convidados.",
                        "如果共享允许访客，请留空。", "如果共用允許訪客，請留空。"},
    LauncherTranslation{"The password for the selected account.",
                        "Le mot de passe du compte choisi.", "Das Passwort für das gewählte Konto.",
                        "La contraseña de la cuenta elegida.", "La password dell'account scelto.",
                        "A palavra-passe da conta escolhida.", "所选帐户的密码。",
                        "所選帳戶的密碼。"},
    LauncherTranslation{
        "Usually optional on home networks.", "Généralement facultatif sur un réseau domestique.",
        "In Heimnetzen meist nicht nötig.", "Normalmente opcional en redes domésticas.",
        "Di solito facoltativo nelle reti domestiche.", "Normalmente opcional em redes domésticas.",
        "家庭网络通常无需填写。", "家用網路通常不需填寫。"},
    LauncherTranslation{"Reconnect this share when the launcher opens.",
                        "Reconnecte ce partage à l'ouverture du lanceur.",
                        "Verbindet diese Freigabe beim Öffnen des Launchers wieder.",
                        "Vuelve a conectar este recurso al abrir el lanzador.",
                        "Ricollega questa condivisione all'apertura del launcher.",
                        "Volta a ligar esta partilha ao abrir o iniciador.",
                        "打开启动器时重新连接此共享。", "開啟啟動器時重新連線此共用。"},
    LauncherTranslation{"Validate the fields and connect to the share.",
                        "Vérifie les champs et se connecte au partage.",
                        "Prüft die Felder und verbindet mit der Freigabe.",
                        "Comprueba los campos y conecta con el recurso.",
                        "Verifica i campi e si collega alla condivisione.",
                        "Verifica os campos e liga-se à partilha.", "检查各字段并连接到共享。",
                        "檢查各欄位並連線到共用。"},
    LauncherTranslation{"Cancelling...", "Annulation...", "Wird abgebrochen...", "Cancelando...",
                        "Annullamento...", "A cancelar...", "正在取消...", "正在取消..."},
    LauncherTranslation{"Working", "En cours", "In Arbeit", "En curso", "In corso", "A trabalhar",
                        "处理中", "處理中"},
    LauncherTranslation{"File transfer", "Transfert de fichiers", "Dateiübertragung",
                        "Transferencia de archivos", "Trasferimento file",
                        "Transferência de ficheiros", "文件传输", "檔案傳輸"},
    LauncherTranslation{"Choose an icon", "Choisir une icône", "Symbol auswählen", "Elige un icono",
                        "Scegli un'icona", "Escolher um ícone", "选择图标", "選擇圖示"},
    LauncherTranslation{"Choose cover artwork", "Choisir une jaquette", "Cover auswählen",
                        "Elige una carátula", "Scegli la copertina", "Escolher capa", "选择封面",
                        "選擇封面"},
    LauncherTranslation{"No release notes were provided.", "Aucune note de version.",
                        "Keine Versionshinweise vorhanden.", "No hay notas de la versión.",
                        "Nessuna nota di rilascio.", "Sem notas de versão.", "没有发行说明。",
                        "沒有版本說明。"},
    LauncherTranslation{"Clear game settings?", "Effacer les paramètres du jeu ?",
                        "Spieleinstellungen zurücksetzen?", "¿Borrar los ajustes del juego?",
                        "Cancellare le impostazioni del gioco?", "Limpar as definições do jogo?",
                        "清除游戏设置？", "清除遊戲設定？"},
    LauncherTranslation{"This game's settings return to the global settings.",
                        "Ce jeu utilisera de nouveau les paramètres globaux.",
                        "Dieses Spiel nutzt wieder die globalen Einstellungen.",
                        "Este juego volverá a usar los ajustes globales.",
                        "Questo gioco tornerà a usare le impostazioni globali.",
                        "Este jogo volta a usar as definições globais.",
                        "此游戏将恢复使用全局设置。", "此遊戲將恢復使用全域設定。"},
    LauncherTranslation{"Game settings cleared", "Paramètres du jeu effacés",
                        "Spieleinstellungen zurückgesetzt", "Ajustes del juego borrados",
                        "Impostazioni del gioco cancellate", "Definições do jogo limpas",
                        "游戏设置已清除", "遊戲設定已清除"},
    LauncherTranslation{"Game deleted", "Jeu supprimé", "Spiel gelöscht", "Juego eliminado",
                        "Gioco eliminato", "Jogo eliminado", "游戏已删除", "遊戲已刪除"},
    LauncherTranslation{"Connecting SMB share", "Connexion au partage SMB",
                        "SMB-Freigabe wird verbunden", "Conectando el recurso SMB",
                        "Connessione alla condivisione SMB", "A ligar à partilha SMB",
                        "正在连接 SMB 共享", "正在連線 SMB 共用"},
    LauncherTranslation{"Searching SteamGridDB", "Recherche sur SteamGridDB",
                        "SteamGridDB wird durchsucht", "Buscando en SteamGridDB",
                        "Ricerca su SteamGridDB", "A pesquisar no SteamGridDB",
                        "正在搜索 SteamGridDB", "正在搜尋 SteamGridDB"},
    LauncherTranslation{"Loading available artwork", "Chargement des images",
                        "Bilder werden geladen", "Cargando las imágenes",
                        "Caricamento delle immagini", "A carregar as imagens", "正在加载可用图片",
                        "正在載入可用圖片"},
    LauncherTranslation{"Downloading selected cover", "Téléchargement de la jaquette",
                        "Cover wird heruntergeladen", "Descargando la carátula",
                        "Download della copertina", "A transferir a capa", "正在下载所选封面",
                        "正在下載所選封面"},
    LauncherTranslation{"Assign", "Attribuer", "Zuweisen", "Asignar", "Assegna", "Atribuir", "分配",
                        "指派"},
    LauncherTranslation{"Delete game", "Supprimer le jeu", "Spiel löschen", "Eliminar juego",
                        "Elimina gioco", "Eliminar jogo", "删除游戏", "刪除遊戲"},
    LauncherTranslation{"Hold Plus to clear", "Maintenir Plus : effacer", "Plus halten: löschen",
                        "Mantén Más: borrar", "Tieni premuto Più: cancella", "Manter Mais: limpar",
                        "按住 + 键清除", "按住 + 鍵清除"},
    LauncherTranslation{"Hold Minus to cancel", "Maintenir Moins : annuler",
                        "Minus halten: abbrechen", "Mantén Menos: cancelar",
                        "Tieni premuto Meno: annulla", "Manter Menos: cancelar", "按住 - 键取消",
                        "按住 - 鍵取消"},
    LauncherTranslation{"Log out", "Se déconnecter", "Abmelden", "Cerrar sesión", "Esci",
                        "Terminar sessão", "退出登录", "登出"},
    LauncherTranslation{"Overwrite", "Remplacer", "Überschreiben", "Sobrescribir", "Sovrascrivi",
                        "Substituir", "覆盖", "覆寫"},
    LauncherTranslation{"Repair", "Réparer", "Reparieren", "Reparar", "Ripara", "Reparar", "修复",
                        "修復"},
    LauncherTranslation{"Uninstall", "Désinstaller", "Deinstallieren", "Desinstalar", "Disinstalla",
                        "Desinstalar", "卸载", "解除安裝"},
    LauncherTranslation{"Game folders", "Dossiers de jeux", "Spieleordner", "Carpetas de juegos",
                        "Cartelle dei giochi", "Pastas de jogos", "游戏文件夹", "遊戲資料夾"},
    LauncherTranslation{"File manager", "Gestionnaire de fichiers", "Dateimanager",
                        "Gestor de archivos", "Gestione file", "Gestor de ficheiros", "文件管理器",
                        "檔案管理員"},
    LauncherTranslation{"SMB network shares", "Partages réseau SMB", "SMB-Netzwerkfreigaben",
                        "Recursos de red SMB", "Condivisioni di rete SMB", "Partilhas de rede SMB",
                        "SMB 网络共享", "SMB 網路共用"},
    LauncherTranslation{"Save data", "Sauvegardes", "Spielstände", "Datos guardados",
                        "Dati di salvataggio", "Dados guardados", "存档数据", "存檔資料"},
    LauncherTranslation{"Installed content", "Contenu installé", "Installierte Inhalte",
                        "Contenido instalado", "Contenuti installati", "Conteúdo instalado",
                        "已安装的内容", "已安裝的內容"},
    LauncherTranslation{"Manage GC/Wii saves", "Gérer les sauvegardes GC/Wii",
                        "GC-/Wii-Spielstände verwalten", "Gestionar datos de GC/Wii",
                        "Gestisci i salvataggi GC/Wii", "Gerir dados guardados GC/Wii",
                        "管理 GC/Wii 存档", "管理 GC/Wii 存檔"},
    LauncherTranslation{"SteamGridDB batch", "Tous les jeux, via SteamGridDB",
                        "Alle Spiele über SteamGridDB", "Todos los juegos, con SteamGridDB",
                        "Tutti i giochi, da SteamGridDB", "Todos os jogos, via SteamGridDB",
                        "通过 SteamGridDB 批量下载", "透過 SteamGridDB 批次下載"},
    LauncherTranslation{"connected", "connectés", "verbunden", "conectados", "connesse", "ligadas",
                        "已连接", "已連線"},
    LauncherTranslation{"title", "titre", "Titel", "título", "titolo", "título", "个标题",
                        "個標題"},
    LauncherTranslation{"titles", "titres", "Titel", "títulos", "titoli", "títulos", "个标题",
                        "個標題"},
    LauncherTranslation{"Delete game?", "Supprimer le jeu ?", "Spiel löschen?",
                        "¿Eliminar el juego?", "Eliminare il gioco?", "Eliminar o jogo?",
                        "删除游戏？", "刪除遊戲？"},
    LauncherTranslation{"This permanently deletes the game file.",
                        "Le fichier du jeu sera supprimé définitivement.",
                        "Die Spieldatei wird endgültig gelöscht.",
                        "El archivo del juego se eliminará para siempre.",
                        "Il file del gioco verrà eliminato definitivamente.",
                        "O ficheiro do jogo será eliminado para sempre.", "游戏文件将被永久删除。",
                        "遊戲檔案將被永久刪除。"},
    LauncherTranslation{"This cannot be undone.", "Cette action est irréversible.",
                        "Das kann nicht rückgängig gemacht werden.",
                        "Esta acción no se puede deshacer.",
                        "Questa azione non può essere annullata.",
                        "Esta ação não pode ser anulada.", "此操作无法撤消。", "此操作無法復原。"},
    LauncherTranslation{"Select game folder", "Choisir un dossier de jeux",
                        "Spieleordner auswählen", "Elige una carpeta de juegos",
                        "Scegli la cartella dei giochi", "Escolher pasta de jogos",
                        "选择游戏文件夹", "選擇遊戲資料夾"},
    LauncherTranslation{"Select game", "Choisir un jeu", "Spiel auswählen", "Elige un juego",
                        "Scegli un gioco", "Escolher um jogo", "选择游戏", "選擇遊戲"},
    LauncherTranslation{"Actions", "Actions", "Aktionen", "Acciones", "Azioni", "Ações", "操作",
                        "操作"},
    LauncherTranslation{"Paste", "Coller", "Einfügen", "Pegar", "Incolla", "Colar", "粘贴", "貼上"},
    LauncherTranslation{"Copied to clipboard", "Prêt à être copié", "Zum Kopieren vorgemerkt",
                        "Listo para copiar", "Pronto per la copia", "Pronto para copiar",
                        "已复制到剪贴板", "已複製到剪貼簿"},
    LauncherTranslation{"Move queued", "Prêt à être déplacé", "Zum Verschieben vorgemerkt",
                        "Listo para mover", "Pronto per lo spostamento", "Pronto para mover",
                        "已准备移动", "已準備移動"},
    LauncherTranslation{"Folder already added", "Dossier déjà ajouté",
                        "Ordner ist bereits hinzugefügt", "La carpeta ya está añadida",
                        "Cartella già aggiunta", "Pasta já adicionada", "文件夹已添加过",
                        "資料夾已新增過"},
    LauncherTranslation{"Remove game folder?", "Retirer le dossier de jeux ?",
                        "Spieleordner entfernen?", "¿Quitar la carpeta de juegos?",
                        "Rimuovere la cartella dei giochi?", "Remover a pasta de jogos?",
                        "移除游戏文件夹？", "移除遊戲資料夾？"},
    LauncherTranslation{"No files will be deleted.", "Aucun fichier ne sera supprimé.",
                        "Es werden keine Dateien gelöscht.", "No se eliminará ningún archivo.",
                        "Nessun file verrà eliminato.", "Nenhum ficheiro será eliminado.",
                        "不会删除任何文件。", "不會刪除任何檔案。"},
    LauncherTranslation{"Remove SMB share?", "Retirer le partage SMB ?", "SMB-Freigabe entfernen?",
                        "¿Quitar el recurso SMB?", "Rimuovere la condivisione SMB?",
                        "Remover a partilha SMB?", "移除 SMB 共享？", "移除 SMB 共用？"},
    LauncherTranslation{"Saved folders on this share will also be removed.",
                        "Les dossiers enregistrés sur ce partage seront aussi retirés.",
                        "Gespeicherte Ordner auf dieser Freigabe werden ebenfalls entfernt.",
                        "También se quitarán las carpetas guardadas de este recurso.",
                        "Verranno rimosse anche le cartelle salvate su questa condivisione.",
                        "As pastas guardadas nesta partilha também serão removidas.",
                        "此共享上已保存的文件夹也会被移除。", "此共用上已儲存的資料夾也會被移除。"},
    LauncherTranslation{"Connecting...", "Connexion...", "Wird verbunden...", "Conectando...",
                        "Connessione...", "A ligar...", "正在连接...", "正在連線..."},
    LauncherTranslation{"Reconnecting...", "Reconnexion...", "Wird erneut verbunden...",
                        "Reconectando...", "Riconnessione...", "A ligar de novo...",
                        "正在重新连接...", "正在重新連線..."},
    LauncherTranslation{"Connection failed", "Échec de la connexion", "Verbindung fehlgeschlagen",
                        "Error de conexión", "Connessione non riuscita", "Falha na ligação",
                        "连接失败", "連線失敗"},
    LauncherTranslation{
        "A friendly name shown only in Dolphin.", "Un nom affiché seulement dans Dolphin.",
        "Ein Name, der nur in Dolphin angezeigt wird.", "Un nombre que solo se muestra en Dolphin.",
        "Un nome mostrato solo in Dolphin.", "Um nome mostrado apenas no Dolphin.",
        "仅在 Dolphin 中显示的名称。", "僅在 Dolphin 中顯示的名稱。"},
    LauncherTranslation{"Nested folders are supported.", "Les sous-dossiers sont acceptés.",
                        "Unterordner sind möglich.", "Se admiten subcarpetas.",
                        "Sono ammesse le sottocartelle.", "São aceites subpastas.",
                        "支持子文件夹。", "支援子資料夾。"},
    LauncherTranslation{"Use the account configured on your NAS or PC.",
                        "Utilisez le compte configuré sur votre NAS ou votre PC.",
                        "Verwende das Konto, das auf deinem NAS oder PC eingerichtet ist.",
                        "Usa la cuenta configurada en tu NAS o PC.",
                        "Usa l'account configurato sul tuo NAS o PC.",
                        "Use a conta configurada no seu NAS ou PC.",
                        "请使用在 NAS 或电脑上设置的帐户。", "請使用在 NAS 或電腦上設定的帳戶。"},
    LauncherTranslation{
        "The value is masked on this screen.", "La valeur est masquée sur cet écran.",
        "Der Wert wird hier verdeckt angezeigt.", "El valor se oculta en esta pantalla.",
        "Il valore è nascosto in questa schermata.", "O valor está oculto neste ecrã.",
        "此屏幕上不会显示明文。", "此畫面上不會顯示明文。"},
    LauncherTranslation{"Turn this off for manually connected shares.",
                        "À désactiver pour les partages connectés à la main.",
                        "Für manuell verbundene Freigaben ausschalten.",
                        "Desactívalo para los recursos que conectes a mano.",
                        "Disattivalo per le condivisioni collegate a mano.",
                        "Desative para as partilhas ligadas manualmente.",
                        "手动连接的共享请关闭此项。", "手動連線的共用請關閉此項。"},
    LauncherTranslation{"Connection errors will be shown after saving.",
                        "Les erreurs de connexion s'afficheront après l'enregistrement.",
                        "Verbindungsfehler werden nach dem Speichern angezeigt.",
                        "Los errores de conexión se mostrarán después de guardar.",
                        "Gli errori di connessione verranno mostrati dopo il salvataggio.",
                        "Os erros de ligação serão mostrados depois de guardar.",
                        "保存后会显示连接错误。", "儲存後會顯示連線錯誤。"},
    LauncherTranslation{"Show Wii Menu", "Afficher le menu Wii", "Wii-Menü anzeigen",
                        "Mostrar el menú de Wii", "Mostra il menu Wii", "Mostrar o Menu Wii",
                        "显示 Wii 菜单", "顯示 Wii 選單"},
    LauncherTranslation{"Dolphin Update", "Mise à jour de Dolphin", "Dolphin-Update",
                        "Actualización de Dolphin", "Aggiornamento di Dolphin",
                        "Atualização do Dolphin", "Dolphin 更新", "Dolphin 更新"},
    LauncherTranslation{"Installed:", "Installé :", "Installiert:", "Instalado:", "Installato:",
                        "Instalado:", "已安装：", "已安裝："},
    LauncherTranslation{"is available", "est disponible", "ist verfügbar", "está disponible",
                        "è disponibile", "está disponível", "可用", "可用"},
    LauncherTranslation{"available", "disponible", "verfügbar", "disponible", "disponibile",
                        "disponível", "可用", "可用"},
    LauncherTranslation{"You are up to date", "Vous êtes à jour", "Alles ist aktuell",
                        "Está actualizado", "È aggiornato", "Está atualizado", "已是最新版本",
                        "已是最新版本"},
    LauncherTranslation{"Up to date", "À jour", "Aktuell", "Actualizado", "Aggiornato",
                        "Atualizado", "已是最新", "已是最新"},
    LauncherTranslation{"Check again", "Vérifier à nouveau", "Erneut prüfen", "Comprobar de nuevo",
                        "Controlla di nuovo", "Verificar de novo", "重新检查", "重新檢查"},
    LauncherTranslation{"Download", "Télécharger", "Herunterladen", "Descargar", "Scarica",
                        "Transferir", "下载", "下載"},
    LauncherTranslation{"Open Settings > Launcher > Check for updates",
                        "Ouvrez Paramètres > Lanceur > Rechercher des mises à jour",
                        "Öffne Einstellungen > Launcher > Nach Updates suchen",
                        "Abre Ajustes > Lanzador > Buscar actualizaciones",
                        "Apri Impostazioni > Launcher > Controlla aggiornamenti",
                        "Abra Definições > Iniciador > Procurar atualizações",
                        "打开 设置 > 启动器 > 检查更新", "開啟 設定 > 啟動器 > 檢查更新"},
    LauncherTranslation{"Control", "Commande", "Eingabe", "Control", "Comando", "Controlo", "控制",
                        "控制"},
    LauncherTranslation{"of", "sur", "von", "de", "di", "de", "/", "/"},
    LauncherTranslation{"Press a button, trigger or stick direction",
                        "Appuyez sur un bouton, une gâchette ou inclinez un stick",
                        "Drücke eine Taste oder einen Trigger oder bewege einen Stick",
                        "Pulsa un botón o gatillo, o mueve una palanca",
                        "Premi un pulsante o un grilletto, o muovi una levetta",
                        "Prima um botão ou gatilho, ou mova um manípulo",
                        "请按下按键、扳机或推动摇杆", "請按下按鍵、扳機或推動搖桿"},
    LauncherTranslation{"Release the current control", "Relâchez la commande actuelle",
                        "Lass die aktuelle Taste los", "Suelta el control actual",
                        "Rilascia il comando attuale", "Solte o controlo atual", "请松开当前按键",
                        "請放開目前的按鍵"},
    LauncherTranslation{"Keep holding Plus to clear", "Maintenez encore Plus pour effacer",
                        "Plus weiter halten zum Löschen", "Sigue manteniendo Más para borrar",
                        "Continua a tenere premuto Più per cancellare",
                        "Continue a manter Mais para limpar", "继续按住 + 键清除",
                        "繼續按住 + 鍵清除"},
    LauncherTranslation{
        "Keep holding Minus to cancel", "Maintenez encore Moins pour annuler",
        "Minus weiter halten zum Abbrechen", "Sigue manteniendo Menos para cancelar",
        "Continua a tenere premuto Meno per annullare", "Continue a manter Menos para cancelar",
        "继续按住 - 键取消", "繼續按住 - 鍵取消"},
    LauncherTranslation{"Control assigned", "Commande attribuée", "Taste zugewiesen",
                        "Control asignado", "Comando assegnato", "Controlo atribuído", "已分配按键",
                        "已指派按鍵"},
    LauncherTranslation{"Control cleared", "Commande effacée", "Zuweisung gelöscht",
                        "Control borrado", "Comando cancellato", "Controlo limpo", "已清除按键",
                        "已清除按鍵"},
    LauncherTranslation{
        "Cancelling at the next safe point...", "Annulation au prochain moment sûr...",
        "Wird an der nächsten sicheren Stelle abgebrochen...",
        "Se cancelará en el próximo punto seguro...", "Annullamento al prossimo punto sicuro...",
        "A cancelar no próximo ponto seguro...", "将在下一个安全点取消...",
        "將在下一個安全點取消..."},
    LauncherTranslation{"Do not remove the active storage device or close Dolphin.",
                        "Ne retirez pas le stockage utilisé et ne fermez pas Dolphin.",
                        "Entferne das verwendete Speichermedium nicht und schließe Dolphin nicht.",
                        "No retires el almacenamiento en uso ni cierres Dolphin.",
                        "Non rimuovere la memoria in uso e non chiudere Dolphin.",
                        "Não remova o armazenamento em uso nem feche o Dolphin.",
                        "请勿移除正在使用的存储设备或关闭 Dolphin。",
                        "請勿移除使用中的儲存裝置或關閉 Dolphin。"},
    LauncherTranslation{"Loading preview...", "Chargement de l'aperçu...",
                        "Vorschau wird geladen...", "Cargando la vista previa...",
                        "Caricamento dell'anteprima...", "A carregar a pré-visualização...",
                        "正在加载预览...", "正在載入預覽..."},
    LauncherTranslation{"Unknown Dolphin error", "Erreur inconnue de Dolphin",
                        "Unbekannter Dolphin-Fehler", "Error desconocido de Dolphin",
                        "Errore sconosciuto di Dolphin", "Erro desconhecido do Dolphin",
                        "未知的 Dolphin 错误", "未知的 Dolphin 錯誤"},
};

std::string NormalizeCode(std::string_view code)
{
  std::string normalized(code);
  std::ranges::transform(normalized, normalized.begin(), [](unsigned char value) {
    return static_cast<char>(std::tolower(value));
  });
  std::ranges::replace(normalized, '_', '-');
  return normalized;
}

std::string ResolveSupportedCode(std::string_view code)
{
  const std::string normalized = NormalizeCode(code);
  for (const LauncherLanguage& language : LANGUAGES)
  {
    if (language.code != "system" && normalized == NormalizeCode(language.code))
      return std::string(language.code);
  }

  // Horizon has region- and script-based Chinese codes: every form maps to the catalogs' locale.
  if (normalized == "zh" || normalized.starts_with("zh-cn") ||
      normalized.starts_with("zh-sg") || normalized.starts_with("zh-hans"))
  {
    return "zh-CN";
  }
  if (normalized.starts_with("zh-tw") || normalized.starts_with("zh-hk") ||
      normalized.starts_with("zh-mo") || normalized.starts_with("zh-hant"))
  {
    return "zh-TW";
  }

  for (const LauncherLanguage& language : LANGUAGES)
  {
    if (language.code != "system" && normalized.starts_with(std::string(language.code) + "-"))
      return std::string(language.code);
  }
  return "en";
}

std::vector<char> ReadBinaryFile(const std::string& path)
{
  File::IOFile file(path, "rb");
  const std::uint64_t size = file.GetSize();
  if (!file || size == 0 || size > std::numeric_limits<std::size_t>::max())
    return {};
  std::vector<char> data(static_cast<std::size_t>(size));
  if (!file.ReadBytes(data.data(), data.size()))
    return {};
  return data;
}
}  // namespace

std::size_t Localization::TransparentHash::operator()(std::string_view value) const noexcept
{
  return std::hash<std::string_view>{}(value);
}

std::span<const LauncherLanguage> Localization::GetLanguages()
{
  return LANGUAGES;
}

int Localization::FindLanguage(std::string_view code)
{
  const std::string normalized = NormalizeCode(code);
  for (std::size_t index = 0; index < LANGUAGES.size(); ++index)
  {
    if (normalized == NormalizeCode(LANGUAGES[index].code))
      return static_cast<int>(index);
  }
  return 0;
}

bool Localization::SetLanguage(std::string_view preference)
{
  int language_index = FindLanguage(preference);
  m_preference = std::string(LANGUAGES[language_index].code);
  m_resolved_code = m_preference == "system" ?
                        ResolveSupportedCode(GetSystemLanguageDefaults().locale) :
                        ResolveSupportedCode(m_preference);

  m_translations.clear();
  if (m_resolved_code != "en")
    LoadMoCatalog("romfs:/i18n/" + m_resolved_code + ".mo");
  AddLauncherTranslations();
  LoadJsonOverrides("romfs:/i18n/launcher/" + m_resolved_code + ".json");
  LoadJsonOverrides("sdmc:/switch/dolphin/i18n/" + m_resolved_code + ".json");
  return true;
}

std::string_view Localization::Translate(std::string_view source) const
{
  const auto found = m_translations.find(source);
  return found == m_translations.end() || found->second.empty() ? source : found->second;
}

std::string Localization::GetDisplayName() const
{
  const int resolved_index = FindLanguage(m_resolved_code);
  const std::string_view resolved_name = LANGUAGES[resolved_index].name;
  if (m_preference != "system")
    return std::string(resolved_name);
  return std::string(Translate("System")) + " (" + std::string(resolved_name) + ")";
}

LauncherFontFamily Localization::GetFontFamily() const
{
  if (m_resolved_code == "zh-CN")
    return LauncherFontFamily::SimplifiedChinese;
  if (m_resolved_code == "zh-TW")
    return LauncherFontFamily::TraditionalChinese;
  if (m_resolved_code == "ko")
    return LauncherFontFamily::Korean;
  return LauncherFontFamily::Standard;
}

void Localization::LoadMoCatalog(const std::string& path)
{
  const std::vector<char> data = ReadBinaryFile(path);
  constexpr std::uint32_t magic = 0x950412de;
  if (data.size() < 28)
    return;

  const auto read_u32 = [&](std::size_t offset, std::uint32_t* output) {
    if (!output || offset > data.size() - sizeof(std::uint32_t))
      return false;
    std::memcpy(output, data.data() + offset, sizeof(*output));
    return true;
  };
  std::uint32_t file_magic = 0;
  std::uint32_t count = 0;
  std::uint32_t original_table = 0;
  std::uint32_t translated_table = 0;
  if (!read_u32(0, &file_magic) || file_magic != magic || !read_u32(8, &count) ||
      !read_u32(12, &original_table) || !read_u32(16, &translated_table) || count > 100000 ||
      static_cast<std::uint64_t>(original_table) + static_cast<std::uint64_t>(count) * 8 >
          data.size() ||
      static_cast<std::uint64_t>(translated_table) + static_cast<std::uint64_t>(count) * 8 >
          data.size())
  {
    return;
  }

  for (std::uint32_t index = 0; index < count; ++index)
  {
    std::uint32_t original_length = 0;
    std::uint32_t original_offset = 0;
    std::uint32_t translated_length = 0;
    std::uint32_t translated_offset = 0;
    if (!read_u32(original_table + index * 8, &original_length) ||
        !read_u32(original_table + index * 8 + 4, &original_offset) ||
        !read_u32(translated_table + index * 8, &translated_length) ||
        !read_u32(translated_table + index * 8 + 4, &translated_offset) ||
        static_cast<std::uint64_t>(original_offset) + original_length > data.size() ||
        static_cast<std::uint64_t>(translated_offset) + translated_length > data.size() ||
        original_length == 0 || translated_length == 0)
    {
      continue;
    }

    std::string_view original(data.data() + original_offset, original_length);
    std::string_view translated(data.data() + translated_offset, translated_length);
    if (original.find('\4') != std::string_view::npos)
      continue;
    if (const std::size_t plural = original.find('\0'); plural != std::string_view::npos)
      original = original.substr(0, plural);
    if (const std::size_t plural = translated.find('\0'); plural != std::string_view::npos)
      translated = translated.substr(0, plural);
    if (!original.empty() && !translated.empty())
      m_translations.insert_or_assign(std::string(original), std::string(translated));
  }
}

void Localization::LoadJsonOverrides(const std::string& path)
{
  if (!File::Exists(path))
    return;
  picojson::value root;
  std::string error;
  if (!JsonFromFile(path, &root, &error) || !root.is<picojson::object>())
    return;
  for (const auto& [source, value] : root.get<picojson::object>())
  {
    if (value.is<std::string>() && !source.empty() && !value.get<std::string>().empty())
      m_translations.insert_or_assign(source, value.get<std::string>());
  }
}

void Localization::AddLauncherTranslations()
{
  int column = 0;
  if (m_resolved_code == "fr")
    column = 1;
  else if (m_resolved_code == "de")
    column = 2;
  else if (m_resolved_code == "es")
    column = 3;
  else if (m_resolved_code == "it")
    column = 4;
  else if (m_resolved_code == "pt")
    column = 5;
  else if (m_resolved_code == "zh-CN")
    column = 6;
  else if (m_resolved_code == "zh-TW")
    column = 7;
  if (column == 0)
    return;

  for (const LauncherTranslation& translation : LAUNCHER_TRANSLATIONS)
  {
    const std::array values = {translation.source, translation.fr,   translation.de,
                               translation.es,     translation.it,   translation.pt,
                               translation.zh_cn,  translation.zh_tw};
    if (!values[column].empty())
      m_translations.try_emplace(std::string(translation.source), std::string(values[column]));
  }
}
}  // namespace DolphinSwitch
