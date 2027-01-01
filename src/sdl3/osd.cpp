#include "osd.h"
#include "../config.h"
#include "../emu.h"
#include "../fifo.h"
#include "../fileio.h"
#include "../vm/event.h"
#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include "../vm/vm.h"

#define OSD_LOG(fmt, ...) do { fprintf(stderr, "[OSD] " fmt "\n", ##__VA_ARGS__); fflush(stderr); } while(0)

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <vector>
static std::string nfd_to_nfc(const std::string& input) {
    if (input.empty()) return input;
    CFStringRef cf_input = CFStringCreateWithCString(kCFAllocatorDefault, input.c_str(), kCFStringEncodingUTF8);
    if (!cf_input) return input;

    CFMutableStringRef cf_mutable = CFStringCreateMutableCopy(kCFAllocatorDefault, 0, cf_input);
    CFStringNormalize(cf_mutable, kCFStringNormalizationFormC);

    CFIndex length = CFStringGetMaximumSizeForEncoding(CFStringGetLength(cf_mutable), kCFStringEncodingUTF8) + 1;
    std::vector<char> buffer(length);
    if (CFStringGetCString(cf_mutable, buffer.data(), length, kCFStringEncodingUTF8)) {
        std::string result(buffer.data());
        CFRelease(cf_input);
        CFRelease(cf_mutable);
        return result;
    }

    CFRelease(cf_input);
    CFRelease(cf_mutable);
    return input;
}
#endif

namespace fs = std::filesystem;

// Localization
enum class Language {
  ENGLISH,
  JAPANESE,
  CHINESE,
  KOREAN,
  SPANISH,
  FRENCH,
  ITALIAN,
  GERMAN
};

static Language current_lang = Language::ENGLISH;
static Language pending_lang = Language::ENGLISH;
static bool language_change_pending = false;

struct Msg {
  const char* en;
  const char* jp;
  const char* zh;
  const char* ko;
  const char* es;
  const char* fr;
  const char* it;
  const char* de;
  operator const char*() const {
    switch (current_lang) {
      case Language::JAPANESE: return jp;
      case Language::CHINESE:  return zh;
      case Language::KOREAN:   return ko;
      case Language::SPANISH:  return es;
      case Language::FRENCH:   return fr;
      case Language::ITALIAN:  return it;
      case Language::GERMAN:   return de;
      default:                 return en;
    }
  }
};

namespace Lang {
  static constexpr Msg Control = {"Control", "コントロール", "控制", "컨트롤", "Control", "Contrôle", "Controllo", "Steuerung"};
  static constexpr Msg Reset = {"Reset", "リセット", "重置", "초기화", "Reiniciar", "Réinitialiser", "Reset", "Zurücksetzen"};
  static constexpr Msg FullSpeed = {"Uncapped", "リミッター解除", "解除限制", "제한 해제", "Sin límite", "Sans limite", "Senza limite", "Unbegrenzt"};
  static constexpr Msg Paste = {"Paste", "貼り付け", "粘贴", "붙여넣기", "Pegar", "Coller", "Incolla", "Einfügen"};
  static constexpr Msg StopPaste = {"Stop Pasting", "貼り付け停止", "停止粘贴", "붙여넣기 중지", "Detener pegado", "Arrêter le collage", "Interrompi incolla", "Einfügen stoppen"};
  static constexpr Msg RomajiToKana = {"Romaji to Kana", "ローマ字かな変換", "罗马字转假名", "로마자 카나 변환", "Romaji a Kana", "Romaji vers Kana", "Romaji in Kana", "Romaji zu Kana"};
  static constexpr Msg System = {"System", "システム", "系统", "시스템", "Sistema", "Système", "Sistema", "System"};
  static constexpr Msg ResumeOnLaunch = {"Resume where you left off", "前回の状態から再開", "从上次的状态继续", "이전 상태에서 재개", "Reanudar donde lo dejaste", "Reprendre là où vous vous étiez arrêté", "Riprendi da dove avevi lasciato", "Dort fortsetzen, wo du aufgehört hast"};
  static constexpr Msg ResumeFailed = {
      "Could not resume the previous session. It was kept as pc8801ma.resume.sta.bak.",
      "前回の状態から再開できませんでした。前回の状態は pc8801ma.resume.sta.bak として残してあります。",
      "无法从上次的状态继续。上次的状态已保留为 pc8801ma.resume.sta.bak。",
      "이전 상태에서 재개하지 못했습니다. 이전 상태는 pc8801ma.resume.sta.bak 으로 남겨 두었습니다.",
      "No se pudo reanudar la sesión anterior. Se conservó como pc8801ma.resume.sta.bak.",
      "Impossible de reprendre la session précédente. Elle a été conservée sous pc8801ma.resume.sta.bak.",
      "Impossibile riprendere la sessione precedente. È stata conservata come pc8801ma.resume.sta.bak.",
      "Die vorherige Sitzung konnte nicht fortgesetzt werden. Sie wurde als pc8801ma.resume.sta.bak aufbewahrt."};
  static constexpr Msg ResetOnDD = {"Reset on D&D", "D&D時にリセット", "拖放时重置", "D&D시 초기화", "Reiniciar al arrastrar y soltar", "Réinitialiser au glisser-déposer", "Reset al trascinamento", "Zurücksetzen bei Drag & Drop"};
  static constexpr Msg SaveState = {"Save State", "状態保存", "保存存档", "상태 저장", "Guardar estado", "Sauvegarder l'état", "Salva stato", "Zustand speichern"};
  static constexpr Msg LoadState = {"Load State", "状態復元", "读取存档", "상태 불러오기", "Cargar estado", "Charger l'état", "Carica stato", "Zustand laden"};
  static constexpr Msg NoData = {"(No Data)", "(データなし)", "(无数据)", "(데이터 없음)", "(Sin datos)", "(Aucune donnée)", "(Nessun dato)", "(Keine Daten)"};
  static constexpr Msg StateDialogMenu = {"Save / Load State...", "状態保存・復元...", "保存／读取存档...", "상태 저장 · 불러오기...", "Guardar / cargar estado...", "Sauvegarder / charger l'état...", "Salva / carica stato...", "Zustand speichern / laden..."};
  static constexpr Msg StateDialogTitle = {"Save / Load State", "状態保存・復元", "保存／读取存档", "상태 저장 · 불러오기", "Guardar / cargar estado", "Sauvegarder / charger l'état", "Salva / carica stato", "Zustand speichern / laden"};
  static constexpr Msg Slot = {"Slot %d", "スロット %d", "槽 %d", "슬롯 %d", "Ranura %d", "Emplacement %d", "Slot %d", "Slot %d"};
  static constexpr Msg SaveBtn = {"Save", "保存", "保存", "저장", "Guardar", "Sauvegarder", "Salva", "Speichern"};
  static constexpr Msg LoadBtn = {"Load", "復元", "读取", "불러오기", "Cargar", "Charger", "Carica", "Laden"};
  static constexpr Msg CloseBtn = {"Close", "閉じる", "关闭", "닫기", "Cerrar", "Fermer", "Chiudi", "Schließen"};
  static constexpr Msg DeleteBtn = {"Delete", "削除", "删除", "삭제", "Eliminar", "Supprimer", "Elimina", "Löschen"};
  static constexpr Msg CancelBtn = {"Cancel", "キャンセル", "取消", "취소", "Cancelar", "Annuler", "Annulla", "Abbrechen"};
  static constexpr Msg OverwriteBtn = {"Overwrite", "上書き", "覆盖", "덮어쓰기", "Sobrescribir", "Écraser", "Sovrascrivi", "Überschreiben"};
  static constexpr Msg ConfirmOverwriteState = {
      "Overwrite the state in slot %d?\nThis cannot be undone.",
      "スロット %d の状態を上書きしますか？\nこの操作は元に戻せません。",
      "要覆盖槽 %d 的存档吗？\n此操作无法撤销。",
      "슬롯 %d의 상태를 덮어쓰시겠습니까?\n이 작업은 되돌릴 수 없습니다.",
      "¿Sobrescribir el estado de la ranura %d?\nEsta acción no se puede deshacer.",
      "Écraser l'état de l'emplacement %d ?\nCette action est irréversible.",
      "Sovrascrivere lo stato nello slot %d?\nL'operazione non può essere annullata.",
      "Zustand in Slot %d überschreiben?\nDies kann nicht rückgängig gemacht werden."};
  static constexpr Msg ConfirmDeleteState = {
      "Delete the state in slot %d?\nThis cannot be undone.",
      "スロット %d の状態を削除しますか？\nこの操作は元に戻せません。",
      "要删除槽 %d 的存档吗？\n此操作无法撤销。",
      "슬롯 %d의 상태를 삭제하시겠습니까?\n이 작업은 되돌릴 수 없습니다.",
      "¿Eliminar el estado de la ranura %d?\nEsta acción no se puede deshacer.",
      "Supprimer l'état de l'emplacement %d ?\nCette action est irréversible.",
      "Eliminare lo stato nello slot %d?\nL'operazione non può essere annullata.",
      "Zustand in Slot %d löschen?\nDies kann nicht rückgängig gemacht werden."};
  static constexpr Msg Exit = {"Exit", "終了", "退出", "종료", "Salir", "Quitter", "Esci", "Beenden"};
  static constexpr Msg Insert = {"Insert", "挿入", "插入", "삽입", "Insertar", "Insérer", "Inserisci", "Einlegen"};
  static constexpr Msg Eject = {"Eject", "取り出し", "弹出", "꺼내기", "Expulsar", "Éjecter", "Espelli", "Auswerfen"};
  static constexpr Msg InsertBlank2D = {"Insert Blank 2D Disk", "空の2Dディスクを挿入", "插入空白2D磁盘", "빈 2D 디스크 삽입", "Insertar disco 2D en blanco", "Insérer un disque 2D vierge", "Inserisci disco 2D vuoto", "Leere 2D-Diskette einlegen"};
  static constexpr Msg InsertBlank2HD = {"Insert Blank 2HD Disk", "空の2HDディスクを挿入", "插入空白2HD磁盘", "빈 2HD 디스크 삽입", "Insertar disco 2HD en blanco", "Insérer un disque 2HD vierge", "Inserisci disco 2HD vuoto", "Leere 2HD-Diskette einlegen"};
  static constexpr Msg WriteProtected = {"Write Protected", "書き込み禁止", "写保护", "쓰기 금지", "Protección contra escritura", "Protégé en écriture", "Protetto da scrittura", "Schreibgeschützt"};
  static constexpr Msg CorrectTiming = {"Correct Timing", "正確なタイミング", "精确时序", "정확한 타이밍", "Temporización precisa", "Synchronisation précise", "Temporizzazione precisa", "Genaues Timing"};
  static constexpr Msg IgnoreCRC = {"Ignore CRC Errors", "CRCエラーを無視", "忽略CRC错误", "CRC 오류 무시", "Ignorar errores CRC", "Ignorer les erreurs CRC", "Ignora errori CRC", "CRC-Fehler ignorieren"};
  static constexpr Msg ImageN = {"Image %d", "イメージ %d", "镜像 %d", "이미지 %d", "Imagen %d", "Image %d", "Immagine %d", "Image %d"};
  static constexpr Msg NoDiskInserted = {"(No disk inserted)", "(未挿入)", "(未插入磁盘)", "(디스크 없음)", "(Sin disco)", "(Aucun disque)", "(Nessun disco)", "(Keine Diskette)"};
  static constexpr Msg RecentDisks = {"Recent Disks", "最近使ったディスク", "最近使用的磁盘", "최근 사용한 디스크", "Discos recientes", "Disques récents", "Dischi recenti", "Zuletzt verwendete Disketten"};
  static constexpr Msg Play = {"Play...", "再生...", "播放...", "재생...", "Reproducir...", "Lecture...", "Riproduci...", "Abspielen..."};
  static constexpr Msg Rec = {"Rec...", "録音...", "录音...", "녹음...", "Grabar...", "Enregistrer...", "Registra...", "Aufnehmen..."};
  static constexpr Msg Recording = {"(Rec)", "(録音中)", "(录音中)", "(녹음 중)", "(Grabando)", "(Enregistrement)", "(Registrazione)", "(Aufnahme)"};
  static constexpr Msg NoTapeInserted = {"(No tape inserted)", "(未挿入)", "(未插入磁带)", "(테이프 없음)", "(Sin cinta)", "(Aucune cassette)", "(Nessuna cassetta)", "(Keine Kassette)"};
  static constexpr Msg RecentTapes = {"Recent Tapes", "最近使ったテープ", "最近使用的磁带", "최근 사용한 테이프", "Cintas recientes", "Cassettes récentes", "Cassette recenti", "Zuletzt verwendete Kassetten"};
  static constexpr Msg InsertDisc = {"Insert...", "挿入...", "插入...", "삽입...", "Insertar...", "Insérer...", "Inserisci...", "Einlegen..."};
  static constexpr Msg NoDiscInserted = {"(No disc inserted)", "(未挿入)", "(未插入光盘)", "(디스크 없음)", "(Sin disco)", "(Aucun disque)", "(Nessun disco)", "(Keine Disc)"};
  static constexpr Msg RecentDiscs = {"Recent Discs", "最近使ったCD", "最近使用的光盘", "최근 사용한 CD", "CD recientes", "CD récents", "CD recenti", "Zuletzt verwendete CDs"};
  static constexpr Msg CdOpenFailed = {"Could not open the CD image. A .cue or .ccd file with the same name is needed next to the image.", "CDイメージを開けませんでした。同じ名前の .cue か .ccd ファイルが必要です。", "无法打开CD镜像。需要同名的 .cue 或 .ccd 文件。", "CD 이미지를 열 수 없습니다. 같은 이름의 .cue 또는 .ccd 파일이 필요합니다.", "No se pudo abrir la imagen de CD. Se necesita un archivo .cue o .ccd con el mismo nombre.", "Impossible d'ouvrir l'image CD. Un fichier .cue ou .ccd du même nom est nécessaire.", "Impossibile aprire l'immagine CD. Serve un file .cue o .ccd con lo stesso nome.", "Das CD-Image konnte nicht geöffnet werden. Eine .cue- oder .ccd-Datei mit demselben Namen wird benötigt."};
  static constexpr Msg CdDriveUnavailable = {"The CD-ROM drive is not available.", "CD-ROMドライブがありません。", "没有CD-ROM驱动器。", "CD-ROM 드라이브가 없습니다.", "No hay unidad de CD-ROM.", "Aucun lecteur de CD-ROM.", "Nessuna unità CD-ROM.", "Kein CD-ROM-Laufwerk vorhanden."};
  static constexpr Msg CdBiosMissing = {"CDBIOS.ROM was not found.", "CDBIOS.ROM が見つかりません。", "未找到 CDBIOS.ROM。", "CDBIOS.ROM을 찾을 수 없습니다.", "No se encontró CDBIOS.ROM.", "CDBIOS.ROM est introuvable.", "CDBIOS.ROM non trovato.", "CDBIOS.ROM wurde nicht gefunden."};
  static constexpr Msg SpecialFeatures ={"Special Features", "特殊機能", "特殊功能", "특수 기능", "Funciones especiales", "Fonctions spéciales", "Funzioni speciali", "Sonderfunktionen"};
  static constexpr Msg QuasiCmt = {"QUASI88 Pseudo CMT", "QUASI88 擬似CMT", "QUASI88 模拟CMT", "QUASI88 의사 CMT", "CMT simulado de QUASI88", "CMT simulé QUASI88", "CMT simulato QUASI88", "QUASI88 Pseudo-CMT"};
  static constexpr Msg BootDevice = {"Boot Device", "起動デバイス", "启动设备", "부팅 장치", "Dispositivo de arranque", "Périphérique de démarrage", "Dispositivo di avvio", "Startgerät"};
  static constexpr Msg BootDeviceAuto = {"Auto (CD-ROM, then FD1, then ROM)", "自動 (CD-ROM→FD1→ROM)", "自动 (CD-ROM→FD1→ROM)", "자동 (CD-ROM→FD1→ROM)", "Automático (CD-ROM, FD1, ROM)", "Auto (CD-ROM, puis FD1, puis ROM)", "Automatico (CD-ROM, poi FD1, poi ROM)", "Automatisch (CD-ROM, dann FD1, dann ROM)"};
  static constexpr Msg BootDeviceCd = {"CD-ROM", "CD-ROM", "CD-ROM", "CD-ROM", "CD-ROM", "CD-ROM", "CD-ROM", "CD-ROM"};
  static constexpr Msg BootDeviceRom = {"ROM", "ROM", "ROM", "ROM", "ROM", "ROM", "ROM", "ROM"};
  static constexpr Msg BootDeviceDisk = {"FD", "FD", "FD", "FD", "FD", "FD", "FD", "FD"};
  static constexpr Msg Device = {"Device", "デバイス", "设备", "장치", "Dispositivo", "Appareil", "Dispositivo", "Gerät"};
  static constexpr Msg Boot = {"Boot", "起動モード", "启动模式", "부팅 모드", "Modo de inicio", "Mode de démarrage", "Modalità di avvio", "Startmodus"};
  static constexpr Msg CPU = {"CPU", "CPU", "处理器", "CPU", "CPU", "Processeur", "CPU", "CPU"};
  static constexpr Msg Sound = {"Sound", "サウンド", "声音", "사운드", "Sonido", "Son", "Audio", "Sound"};
  static constexpr Msg ExtRam = {"Extended RAM", "拡張RAM", "扩展内存", "확장 RAM", "RAM extendida", "RAM étendue", "RAM estesa", "Erweiterter RAM"};
  static constexpr Msg MemoryWait = {"Memory Wait", "メモリウェイト", "内存等待", "메모리 웨이트", "Espera de memoria", "Attente mémoire", "Attesa memoria", "Speicher-Wartezyklen"};
  static constexpr Msg ExtRamNone = {"None", "なし", "无", "없음", "Ninguna", "Aucune", "Nessuna", "Keiner"};
  static constexpr Msg Display = {"Display", "表示", "显示", "디스플레이", "Pantalla", "Affichage", "Visualizzazione", "Anzeige"};
  static constexpr Msg HighResolution = {"High Resolution", "高解像度", "高分辨率", "고해상도", "Alta resolución", "Haute résolution", "Alta risoluzione", "Hohe Auflösung"};
  static constexpr Msg Standard = {"Standard", "標準", "标准", "표준", "Estándar", "Standard", "Standard", "Standard"};
  static constexpr Msg ScanlineAuto = {"Set Scanline Automatically", "スキャンライン自動設定", "自动设置扫描线", "스캔라인 자동 설정", "Ajustar líneas de escaneo automáticamente", "Régler les lignes de balayage automatiquement", "Imposta scanline automaticamente", "Scanlines automatisch einstellen"};
  static constexpr Msg Scanline = {"Scanline", "スキャンライン", "扫描线", "스캔라인", "Líneas de escaneo", "Lignes de balayage", "Scanline", "Scanlines"};
  static constexpr Msg IgnorePalette = {"Ignore Palette Changes", "パレット変更を無視", "忽略调色板更改", "팔레트 변경 무시", "Ignorar cambios de paleta", "Ignorer les changements de palette", "Ignora modifiche della palette", "Palettenänderungen ignorieren"};
  static constexpr Msg Host = {"Host", "ホスト", "主机", "호스트", "Host", "Hôte", "Host", "Host"};
  static constexpr Msg AboutMenu = {"About %s...", "%sについて...", "关于%s...", "%s 정보...", "Acerca de %s...", "À propos de %s...", "Informazioni su %s...", "Über %s..."};
  static constexpr Msg AboutTitle = {"About %s", "%sについて", "关于%s", "%s 정보", "Acerca de %s", "À propos de %s", "Informazioni su %s", "Über %s"};
  static constexpr Msg BasedOn = {"Based on ePC-8801MA by Takeda Toshiya", "武田俊也氏の ePC-8801MA をベースにしています", "基于武田俊也的 ePC-8801MA", "Takeda Toshiya의 ePC-8801MA를 기반으로 합니다", "Basado en ePC-8801MA de Takeda Toshiya", "Basé sur ePC-8801MA de Takeda Toshiya", "Basato su ePC-8801MA di Takeda Toshiya", "Basiert auf ePC-8801MA von Takeda Toshiya"};
  static constexpr Msg LibrariesUsed = {"Libraries", "使用ライブラリ", "使用的库", "사용 라이브러리", "Bibliotecas", "Bibliothèques", "Librerie", "Bibliotheken"};
  static constexpr Msg VersionLabel = {"Version %s", "バージョン %s", "版本 %s", "버전 %s", "Versión %s", "Version %s", "Versione %s", "Version %s"};
  static constexpr Msg Screen = {"Screen", "画面", "屏幕", "화면", "Pantalla", "Écran", "Schermo", "Bildschirm"};
  static constexpr Msg Fullscreen = {"Fullscreen", "フルスクリーン", "全屏", "전체 화면", "Pantalla completa", "Plein écran", "Schermo intero", "Vollbild"};
  static constexpr Msg ScreenFilter = {"Screen Filter", "画面フィルタ", "画面滤镜", "화면 필터", "Filtro de pantalla", "Filtre d'écran", "Filtro schermo", "Bildschirmfilter"};
  static constexpr Msg ScaleNearest = {"Nearest Neighbor", "ニアレストネイバー", "最近邻", "최근접 이웃", "Vecino más cercano", "Plus proche voisin", "Vicino più prossimo", "Nächster Nachbar"};
  static constexpr Msg ScaleLinear = {"Bilinear", "バイリニア", "双线性", "바이리니어", "Bilineal", "Bilinéaire", "Bilineare", "Bilinear"};
  static constexpr Msg ScalePixelArt = {"Pixel Art", "ピクセルアート", "像素艺术", "픽셀 아트", "Pixel art", "Pixel art", "Pixel art", "Pixel-Art"};
  static constexpr Msg RgbFilter = {"RGB Filter", "RGBフィルタ", "RGB滤镜", "RGB 필터", "Filtro RGB", "Filtre RGB", "Filtro RGB", "RGB-Filter"};
  static constexpr Msg RecordVideo = {"Record Video", "録画開始", "开始录像", "녹화 시작", "Grabar vídeo", "Enregistrer une vidéo", "Registra video", "Video aufnehmen"};
  static constexpr Msg StopRecordVideo = {"Stop Recording Video", "録画停止", "停止录像", "녹화 중지", "Detener grabación de vídeo", "Arrêter l'enregistrement vidéo", "Interrompi registrazione video", "Videoaufnahme stoppen"};
  static constexpr Msg RecordSound = {"Record Sound...", "録音開始...", "开始录音...", "녹음 시작...", "Grabar sonido...", "Enregistrer le son...", "Registra audio...", "Ton aufnehmen..."};
  static constexpr Msg StopRecordSound = {"Stop Recording Sound", "録音停止", "停止录音", "녹음 중지", "Detener grabación de sonido", "Arrêter l'enregistrement du son", "Interrompi registrazione audio", "Tonaufnahme stoppen"};
  static constexpr Msg ConvertingVideo = {"Converting...", "変換中...", "转换中...", "변환 중...", "Convirtiendo...", "Conversion...", "Conversione...", "Konvertiere..."};
  static constexpr Msg FfmpegNotFound = {"ffmpeg not found", "ffmpeg が見つかりません", "未找到 ffmpeg", "ffmpeg를 찾을 수 없습니다", "No se encontró ffmpeg", "ffmpeg introuvable", "ffmpeg non trovato", "ffmpeg nicht gefunden"};
  static constexpr Msg RecordVideoFailed = {"Video recording failed.", "録画に失敗しました。", "录像失败。", "녹화에 실패했습니다.", "La grabación de vídeo falló.", "L'enregistrement vidéo a échoué.", "Registrazione video non riuscita.", "Videoaufnahme fehlgeschlagen."};
  static constexpr Msg RecordSoundFailed = {"Sound recording failed.", "録音に失敗しました。", "录音失败。", "녹음에 실패했습니다.", "La grabación de sonido falló.", "L'enregistrement du son a échoué.", "Registrazione audio non riuscita.", "Tonaufnahme fehlgeschlagen."};
  static constexpr Msg SaveScreenshot = {"Save Screenshot...", "スクリーンショット保存...", "保存截图...", "스크린샷 저장...", "Guardar captura de pantalla...", "Enregistrer une capture d'écran...", "Salva screenshot...", "Screenshot speichern..."};
  static constexpr Msg Input = {"Input", "入力", "输入", "입력", "Entrada", "Entrée", "Input", "Eingabe"};
  static constexpr Msg EnableMouseInput = {"Enable Mouse Input", "マウス入力を有効化", "启用鼠标输入", "마우스 입력 사용", "Activar entrada de ratón", "Activer l'entrée souris", "Abilita input del mouse", "Mauseingabe aktivieren"};
  static constexpr Msg ReleaseMouseCaptureHint = {"F12 releases mouse capture", "F12でマウスキャプチャを解放", "按F12释放鼠标捕获", "F12로 마우스 캡처 해제", "F12 libera la captura del ratón", "F12 libère la capture de la souris", "F12 rilascia la cattura del mouse", "F12 gibt die Maus frei"};
  static constexpr Msg MouseMode = {"Mouse Mode", "マウス方式", "鼠标模式", "마우스 모드", "Modo de ratón", "Mode souris", "Modalità mouse", "Mausmodus"};
  static constexpr Msg Mouse = {"Bus Mouse (PC-8872)", "バスマウス (PC-8872)", "总线鼠标 (PC-8872)", "버스 마우스 (PC-8872)", "Ratón de bus (PC-8872)", "Souris bus (PC-8872)", "Mouse bus (PC-8872)", "Busmaus (PC-8872)"};
  static constexpr Msg MouseAsJoystick = {"Mouse as Joystick", "マウス擬似ジョイスティック", "鼠标模拟游戏杆", "마우스 조이스틱 모드", "Ratón como joystick", "Souris comme joystick", "Mouse come joystick", "Maus als Joystick"};
  static constexpr Msg MouseSensitivity = {"Mouse Sensitivity", "マウス感度", "鼠标灵敏度", "마우스 감도", "Sensibilidad del ratón", "Sensibilité de la souris", "Sensibilità del mouse", "Mausempfindlichkeit"};
  static constexpr Msg MapCursorToNumpad = {"Map cursor keys to Numpad", "カーソルキーをテンキーに割当", "映射方向键到数字键盘", "방향키를 숫자 키패드에 할당", "Mapear cursores al teclado numérico", "Mapper les flèches sur le pavé numérique", "Tasti cursore sul tastierino numerico", "Pfeiltasten auf Ziffernblock legen"};
  static constexpr Msg MapDigitToNumpad = {"Map number keys to Numpad", "数字キーをテンキーに割当", "映射数字键到数字键盘", "숫자 키를 숫자 키패드에 할당", "Mapear números al teclado numérico", "Mapper les chiffres sur le pavé numérique", "Tasti numerici sul tastierino numerico", "Zifferntasten auf Ziffernblock legen"};
  static constexpr Msg KeyboardLayout = {"Keyboard Layout", "キーボード配列", "键盘布局", "키보드 배열", "Distribución de teclado", "Disposition du clavier", "Layout tastiera", "Tastaturlayout"};
  static constexpr Msg KeyboardLayoutUS = {"US", "US配列", "US布局", "US 배열", "US", "US", "US", "US"};
  static constexpr Msg KeyboardLayoutJIS = {"JIS", "JIS配列", "JIS布局", "JIS 배열", "JIS", "JIS", "JIS", "JIS"};
  static constexpr Msg SamplingFrequency = {"Sampling Frequency", "サンプリング周波数", "采样率", "샘플링 주파수", "Frecuencia de muestreo", "Fréquence d'échantillonnage", "Frequenza di campionamento", "Abtastrate"};
  static constexpr Msg AudioLatency = {"Audio Latency", "オーディオレイテンシ", "音频延迟", "오디오 지연", "Latencia de audio", "Latence audio", "Latenza audio", "Audiolatenz"};
  static constexpr Msg RealtimeMix = {"Realtime Mix", "リアルタイムミックス", "实时混音", "실시간 믹스", "Mezcla en tiempo real", "Mixage en temps réel", "Mix in tempo reale", "Echtzeit-Mix"};
  static constexpr Msg LightWeightMix = {"Light Weight Mix", "軽量ミックス", "轻量混音", "경량 믹스", "Mezcla ligera", "Mixage léger", "Mix leggero", "Leichtgewichtiger Mix"};
  static constexpr Msg MuteFM = {"Mute FM", "FM消音", "FM静音", "FM 음소거", "Silenciar FM", "Couper le son FM", "Silenzia FM", "FM stummschalten"};
  static constexpr Msg MuteSSG = {"Mute SSG", "SSG消音", "SSG静音", "SSG 음소거", "Silenciar SSG", "Couper le son SSG", "Silenzia SSG", "SSG stummschalten"};
  static constexpr Msg MuteADPCM = {"Mute ADPCM", "ADPCM消音", "ADPCM静音", "ADPCM 음소거", "Silenciar ADPCM", "Couper le son ADPCM", "Silenzia ADPCM", "ADPCM stummschalten"};
  static constexpr Msg MuteRhythm = {"Mute Rhythm", "リズム消音", "节奏音静音", "리듬 음소거", "Silenciar ritmo", "Couper le son du rythme", "Silenzia ritmo", "Rhythmus stummschalten"};
  static constexpr Msg DumpMemory = {"Dump Memory...", "メモリダンプ...", "导出内存...", "메모리 덤프...", "Volcar memoria...", "Exporter la mémoire...", "Dump della memoria...", "Speicherabbild erstellen..."};
  static constexpr Msg Debug = {"Debug", "デバッグ", "调试", "디버그", "Depuración", "Débogage", "Debug", "Debug"};
  static constexpr Msg DebugMainCpu = {"Debug Main CPU", "メインCPUをデバッグ", "调试主CPU", "메인 CPU 디버그", "Depurar CPU principal", "Déboguer le CPU principal", "Debug CPU principale", "Haupt-CPU debuggen"};
  static constexpr Msg DebugSubCpu = {"Debug Sub CPU", "サブCPUをデバッグ", "调试子CPU", "서브 CPU 디버그", "Depurar CPU secundaria", "Déboguer le CPU secondaire", "Debug CPU secondaria", "Sub-CPU debuggen"};
  static constexpr Msg CloseDebugger = {"Close Debugger", "デバッガを閉じる", "关闭调试器", "디버거 닫기", "Cerrar depurador", "Fermer le débogueur", "Chiudi debugger", "Debugger schließen"};
  static constexpr Msg LanguageLabel = {"Language", "言語", "语言", "언어", "Idioma", "Langue", "Lingua", "Sprache"};
  // Language names are always shown in their own language (not translated)
  static constexpr const char* LangEn = "English";
  static constexpr const char* LangJp = "日本語";
  static constexpr const char* LangZh = "简体中文";
  static constexpr const char* LangKo = "한국어";
  static constexpr const char* LangEs = "Español";
  static constexpr const char* LangFr = "Français";
  static constexpr const char* LangIt = "Italiano";
  static constexpr const char* LangDe = "Deutsch";
  static constexpr Msg SpeedLabel = {"Speed: x%.2g", "速度: x%.2g", "速度: x%.2g", "속도: x%.2g", "Velocidad: x%.2g", "Vitesse: x%.2g", "Velocità: x%.2g", "Geschwindigkeit: x%.2g"};
  static constexpr Msg SpeedLabelInt = {"Speed: x%d", "速度: x%d", "速度: x%d", "속도: x%d", "Velocidad: x%d", "Vitesse: x%d", "Velocità: x%d", "Geschwindigkeit: x%d"};
  static constexpr Msg Volume = {"Volume", "音量", "音量", "음량", "Volumen", "Volume", "Volume", "Lautstärke"};
  static constexpr Msg FPSView = {"FPS: %.1f", "表示: %.1f", "帧率: %.1f", "표시: %.1f", "FPS: %.1f", "IPS: %.1f", "FPS: %.1f", "FPS: %.1f"};
  static constexpr Msg FPSCore = {"Core: %.1f", "実行: %.1f", "核心: %.1f", "실행: %.1f", "Núcleo: %.1f", "Cœur: %.1f", "Core: %.1f", "Kern: %.1f"};
}

// Alpha mask derived from the supplied mouse.png and reduced to 11x16.
static constexpr uint8_t kMouseIconAlpha[11 * 16] = {
  0x00, 0x03, 0x30, 0x7b, 0xbc, 0x1f, 0x8b, 0xa2, 0x4f, 0x11, 0x00,
  0x05, 0x80, 0x94, 0x54, 0xa3, 0x92, 0xbd, 0x55, 0x79, 0xa1, 0x34,
  0x25, 0x99, 0x07, 0x00, 0x8d, 0x84, 0xb4, 0x19, 0x00, 0x5a, 0x80,
  0x48, 0x7d, 0x00, 0x00, 0x95, 0xc9, 0xd2, 0x1b, 0x00, 0x2a, 0xa3,
  0x65, 0x62, 0x00, 0x00, 0x88, 0xda, 0xc4, 0x1a, 0x00, 0x0f, 0xad,
  0x76, 0x71, 0x00, 0x00, 0x82, 0xe8, 0xc0, 0x1b, 0x00, 0x0b, 0xad,
  0xcd, 0xa6, 0x00, 0x00, 0x75, 0xd3, 0xb8, 0x13, 0x00, 0x16, 0xaa,
  0xa5, 0xc4, 0x0f, 0x00, 0x19, 0xb2, 0x54, 0x00, 0x00, 0x3b, 0xb0,
  0x81, 0xf9, 0x2c, 0x00, 0x00, 0x6b, 0x1f, 0x00, 0x00, 0xa0, 0xc3,
  0x51, 0xcf, 0x4a, 0x00, 0x00, 0x16, 0x07, 0x00, 0x00, 0x9f, 0xc1,
  0x35, 0xed, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8d, 0xd0,
  0x30, 0xff, 0x2e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x70, 0xf5,
  0x1f, 0xd6, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x56, 0xdc,
  0x00, 0x93, 0x72, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x9f, 0x6e,
  0x00, 0x18, 0xa5, 0x78, 0x21, 0x0b, 0x0d, 0x2e, 0x93, 0x88, 0x07,
  0x00, 0x00, 0x13, 0x7e, 0xb8, 0xb8, 0xb8, 0xb1, 0x62, 0x05, 0x00
};

// Get user home directory
static std::string get_home_directory() {
#ifdef _WIN32
  const char* userprofile = getenv("USERPROFILE");
  if (userprofile && userprofile[0] != '\0') {
    return std::string(userprofile);
  }
  // Fallback
  const char* homedrive = getenv("HOMEDRIVE");
  const char* homepath = getenv("HOMEPATH");
  if (homedrive && homepath) {
    return std::string(homedrive) + std::string(homepath);
  }
  return "C:\\";
#else
  const char* home = getenv("HOME");
  if (home && home[0] != '\0') {
    return std::string(home);
  }
  return "/";
#endif
}

#ifdef _WIN32
// Get list of available drive letters on Windows
static std::vector<char> get_available_drives() {
  std::vector<char> drives;
  DWORD drive_mask = GetLogicalDrives();
  for (char letter = 'A'; letter <= 'Z'; letter++) {
    if (drive_mask & (1 << (letter - 'A'))) {
      drives.push_back(letter);
    }
  }
  return drives;
}

// Convert wide string to UTF-8 (for proper Japanese filename support)
static std::string wstring_to_utf8(const std::wstring& wstr) {
  if (wstr.empty()) return std::string();
  int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, NULL, 0, NULL, NULL);
  if (size_needed <= 0) return std::string();
  std::string utf8_str(size_needed - 1, 0);
  WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &utf8_str[0], size_needed, NULL, NULL);
  return utf8_str;
}

// Get UTF-8 encoded path string
static std::string path_to_utf8(const fs::path& p) {
  return wstring_to_utf8(p.wstring());
}

// Convert UTF-8 path text to filesystem path on Windows via UTF-16.
static fs::path utf8_to_fs_path(const char* utf8) {
  if (!utf8) utf8 = "";
  int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
  if (wlen <= 0) {
    return fs::path();
  }
  std::wstring wpath((size_t)wlen - 1, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8, -1, &wpath[0], wlen);
  return fs::path(wpath);
}

// Convert native TCHAR path (config/VM side) to UTF-8 (UI side).
static std::string tchar_path_to_utf8(const _TCHAR* path) {
  if (!path) return std::string();
#if defined(_UNICODE) && defined(SUPPORT_TCHAR_TYPE)
  return wstring_to_utf8(path);
#else
  int wlen = MultiByteToWideChar(CP_ACP, 0, path, -1, NULL, 0);
  if (wlen <= 0) return std::string(path);
  std::wstring wpath((size_t)wlen - 1, L'\0');
  MultiByteToWideChar(CP_ACP, 0, path, -1, &wpath[0], wlen);
  return wstring_to_utf8(wpath);
#endif
}
#else
// On non-Windows, just use string() (assumes UTF-8 locale)
static std::string path_to_utf8(const fs::path& p) {
#ifdef __APPLE__
  return nfd_to_nfc(p.string());
#else
  return p.string();
#endif
}

static fs::path utf8_to_fs_path(const char* utf8) {
  return fs::path(utf8 ? utf8 : "");
}

static std::string tchar_path_to_utf8(const _TCHAR* path) {
  const char* cpath = tchar_to_char(path);
  std::string result = std::string(cpath ? cpath : "");
#ifdef __APPLE__
  return nfd_to_nfc(result);
#else
  return result;
#endif
}
#endif

// Convert UTF-8 path text (UI side) to native TCHAR path (VM/FileIO side).
static const _TCHAR* utf8_path_to_tchar(const char* utf8) {
  if (!utf8) utf8 = "";
#if defined(_WIN32) && defined(_UNICODE) && defined(SUPPORT_TCHAR_TYPE)
  static thread_local wchar_t wbuf[_MAX_PATH];
  int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wbuf, _MAX_PATH);
  if (wlen <= 0) {
    wbuf[0] = L'\0';
  }
  return wbuf;
#elif defined(_WIN32)
  static thread_local char cbuf[_MAX_PATH];
  int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
  if (wlen > 0) {
    std::wstring wtmp((size_t)wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, &wtmp[0], wlen);
    int alen = WideCharToMultiByte(CP_ACP, 0, wtmp.c_str(), -1, NULL, 0, NULL, NULL);
    if (alen > 0) {
      WideCharToMultiByte(CP_ACP, 0, wtmp.c_str(), -1, cbuf, _MAX_PATH, NULL, NULL);
      return cbuf;
    }
  }
  // Fallback: keep original bytes when input is already ACP/non-UTF8.
  my_strcpy_s(cbuf, _MAX_PATH, utf8);
  return cbuf;
#else
  return char_to_tchar(utf8);
#endif
}

static const int kHostFrequencyTable[5] = {
    44100, 48000, 55467, 88200, 96000
};

static int normalize_sound_rate_hz(int rate) {
  if (rate >= 0 && rate < 5) {
    rate = kHostFrequencyTable[rate];
  } else {
    switch (rate) {
    case 5:
      rate = 44100;
      break;
    case 6:
      rate = 55467;
      break;
    case 7:
      rate = 96000;
      break;
    default:
      break;
    }
  }
  if (rate <= 0) {
    rate = 55467;
  }
  return rate;
}

static int sanitize_sound_samples_for_rate(int rate, int samples) {
  if (samples <= 0) {
    samples = rate / 100; // 10ms fallback
  }
  if (samples <= 0) {
    samples = 256;
  }
  return samples;
}

static int samples_to_latency_ms(int rate, int samples) {
  if (rate <= 0 || samples <= 0) {
    return 0;
  }
  return (int)((1000LL * (long long)samples + rate / 2) / rate);
}

static int get_disk_names(const char* path, int drv, EMU* emu) {
  if (!emu) return 0;
  FILEIO fio;
  if (!fio.Fopen(utf8_path_to_tchar(path), FILEIO_READ_BINARY)) return 0;

  int count = 0;
  long file_size = fio.FileLength();
  long offset = 0;

  while (offset < file_size && count < MAX_D88_BANKS) {
    // Read 17 bytes for disk name (D88 spec)
    char name_buf[18];
    fio.Fseek(offset, FILEIO_SEEK_SET);
    fio.Fread(name_buf, 17, 1);
    name_buf[17] = '\0';

    // Convert to wide char or keep as is depending on platform
    sjis_to_utf8(name_buf, emu->d88_file[drv].disk_name[count], sizeof(emu->d88_file[drv].disk_name[count]));

    fio.Fseek(offset + 0x1c, FILEIO_SEEK_SET);
    uint32_t disk_size = fio.FgetUint32_LE();
    if (disk_size == 0) break;

    offset += disk_size;
    count++;
  }
  fio.Fclose();
  emu->d88_file[drv].bank_num = count;
  my_tcscpy_s(emu->d88_file[drv].path, _MAX_PATH, utf8_path_to_tchar(path));
  return count;
}

std::string absolute_utf8_path(const std::string &utf8) {
  if (utf8.empty()) return utf8;
  std::error_code ec;
  fs::path abs = fs::absolute(utf8_to_fs_path(utf8.c_str()), ec);
  return ec ? utf8 : path_to_utf8(abs);
}

OSD::OSD() {
  main_thread_id = std::this_thread::get_id();
  lock_count = 0;
  terminated = false;
  debugger_window_state.store(DebuggerWindowState::Closed);
  debugger_window = NULL;
  debugger_renderer = NULL;
  debugger_imgui_ctx = NULL;
  debugger_console_escape_down.store(false);
  debugger_console_cur_attr = OSD_CONSOLE_RED | OSD_CONSOLE_GREEN | OSD_CONSOLE_BLUE;
  debugger_console_scroll_to_bottom = false;
  vm = NULL;
  emu = NULL;
  window = NULL;
  renderer = NULL;
  screen_texture = NULL;
  filter_texture = NULL;
  filter_width = filter_height = 0;
  audio_stream = NULL;
  sound_rate = 0;
  sound_samples = 0;
  audio_speed_ratio = 1.0f;
  audio_src_rate = 0;
  audio_dst_rate = 0;
  requested_audio_rate = 0;
  requested_audio_latency_ms = 0;
  audio_paused_by_ui = false;
  joystick = NULL;
  vm_mutex = SDL_CreateMutex();
  last_fps_tick = 0;
  frame_count = 0;
  current_fps = 0.0f;
  last_emu_fps_tick = 0;
  last_emu_progress_tick = 0;
  emu_frames_accum = 0;
  emu_fps = 0.0f;
  key_shift_pressed = false;
  key_shift_released = false;
  key_caps_locked = false;
  show_menu = true;
  pending_memdump = false;
  native_dialog_open = false;
  prev_native_dialog_open = false;
  imgui_initialized = false;
  ui_interacting = false;
  ui_interacting_reason = UI_REASON_NONE;
  prev_ui_interacting = false;
  applied_vsync_mode = -1;
  requested_window_w = 0;
  requested_window_h = 0;
  window_pos_tracking_suspended = false;
  last_ui_interaction_tick = SDL_GetTicks();
  fd1_path[0] = _T('\0');
  fd2_path[0] = _T('\0');
  pending_blank_type = 0;
  pending_tape_play = true;
  vm_screen_buffer = NULL;
  vm_screen_width = 0;
  vm_screen_height = 0;
  screen_skip_line = false;
  vm_screen_rect = {0, 0, 0, 0};
  vm_screen_rect_valid = false;
  mouse_icon_texture = NULL;
  mouse_remainder_x = 0;
  mouse_remainder_y = 0;
  mouse_enabled = false;
  show_state_dialog = false;
  state_dialog_selected = 0;
  show_about_dialog = false;
  for (int i = 0; i < 10; i++) {
    state_thumb_tex[i] = NULL;
    state_thumb_w[i] = 0;
    state_thumb_h[i] = 0;
  }
  memset(key_status, 0, sizeof(key_status));
  memset(key_romaji_active, 0, sizeof(key_romaji_active));
  memset(joy_status, 0, sizeof(joy_status));
  joykey_hat_dir = 0;
  joykey_lstick_dir = 0;
  joykey_rstick_dir = 0;
  memset(joykey_held, 0, sizeof(joykey_held));
  memset(key_physical_held, 0, sizeof(key_physical_held));
  memset(key_pressed_vk, 0, sizeof(key_pressed_vk));
  memset(joykey_btn, 0, sizeof(joykey_btn));
  memset(mouse_status, 0, sizeof(mouse_status));
}

OSD::~OSD() {
  release();
  if (vm_mutex) {
    SDL_DestroyMutex(vm_mutex);
    vm_mutex = NULL;
  }
}

// 履歴配列の先頭にパスを追加する（重複は除去）
static void add_recent_path(_TCHAR (*recent)[_MAX_PATH], const _TCHAR* path) {
  if (!path || path[0] == _T('\0')) return;

  // 入力ポインタが自身の配列内を指している場合に備え、一時バッファにコピー
  _TCHAR new_path[_MAX_PATH];
  my_tcscpy_s(new_path, _MAX_PATH, path);
#ifdef __APPLE__
  // ダイアログとドラッグ&ドロップで NFC/NFD が混在するため、NFC に揃えて保存・比較する
  my_tcscpy_s(new_path, _MAX_PATH, nfd_to_nfc(new_path).c_str());
  for (int i = 0; i < MAX_HISTORY && recent[i][0] != _T('\0'); i++) {
    my_tcscpy_s(recent[i], _MAX_PATH, nfd_to_nfc(recent[i]).c_str());
  }
#endif

  // 一旦、既存の重複をすべて詰めて消去する（古いバグで混入した重複も掃除）
  int write_idx = 0;
  for (int read_idx = 0; read_idx < MAX_HISTORY; read_idx++) {
    if (recent[read_idx][0] == _T('\0')) break;

    // 同じパスでなければ残す
    if (_tcsicmp(recent[read_idx], new_path) != 0) {
      if (write_idx != read_idx) {
        my_tcscpy_s(recent[write_idx], _MAX_PATH, recent[read_idx]);
      }
      write_idx++;
    }
  }
  // 残りの部分を空にする
  for (int i = write_idx; i < MAX_HISTORY; i++) {
    recent[i][0] = _T('\0');
  }

  // 全体を一つ後ろにずらして、先頭に新しいパスを入れる
  for (int i = MAX_HISTORY - 1; i > 0; i--) {
    my_tcscpy_s(recent[i], _MAX_PATH, recent[i-1]);
  }
  my_tcscpy_s(recent[0], _MAX_PATH, new_path);
}

static void add_recent_disk(const _TCHAR* path, int drv) {
  if (drv >= USE_FLOPPY_DISK) return;
  add_recent_path(config.recent_floppy_disk_path[drv], path);
}

static void add_recent_tape(const _TCHAR* path) {
  add_recent_path(config.recent_tape_path[0], path);
}

bool is_tape_file(const std::string &path) {
  std::string ext = path_to_utf8(utf8_to_fs_path(path.c_str()).extension());
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  return (ext == ".cas" || ext == ".cmt" || ext == ".t88" || ext == ".n80");
}

#ifdef USE_COMPACT_DISC
static void add_recent_cd(const _TCHAR* path) {
  add_recent_path(config.recent_compact_disc_path[0], path);
}

// .img is deliberately excluded: it is too generic to claim on drag & drop.
bool is_cd_file(const std::string &path) {
  std::string ext = path_to_utf8(utf8_to_fs_path(path.c_str()).extension());
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  return (ext == ".cue" || ext == ".ccd");
}

// SCSI_CDROM::open needs a .ccd or .cue next to the image, by base name.
static bool cd_image_set_exists(const std::string &path) {
  fs::path p = utf8_to_fs_path(path.c_str());
  std::error_code ec;
  fs::path ccd = p, cue = p;
  ccd.replace_extension(".ccd");
  cue.replace_extension(".cue");
  return fs::exists(ccd, ec) || fs::exists(cue, ec);
}

static bool is_cdbios_present() {
  return FILEIO::IsFileExisting(create_local_path(_T("CDBIOS.ROM")));
}
#endif

void OSD::initialize(int rate, int samples) {
  OSD_LOG("initialize() called with rate=%d, samples=%d", rate, samples);

  OSD_LOG("Calling SDL_Init()...");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS |
                SDL_INIT_JOYSTICK)) {
    OSD_LOG("SDL_Init FAILED: %s", SDL_GetError());
    return;
  }
  OSD_LOG("SDL_Init succeeded");

  // Detect system language
  int locale_count = 0;
  SDL_Locale **locales = SDL_GetPreferredLocales(&locale_count);
  if (locales) {
    for (int i = 0; i < locale_count; i++) {
      if (!locales[i]->language) continue;
      std::string lang = locales[i]->language;
      OSD_LOG("Preferred locale: %s", lang.c_str());
      if (lang == "ja") {
        current_lang = Language::JAPANESE;
        OSD_LOG("Switching UI language to Japanese");
        break;
      } else if (lang == "zh") {
        current_lang = Language::CHINESE;
        OSD_LOG("Switching UI language to Chinese");
        break;
      } else if (lang == "ko") {
        current_lang = Language::KOREAN;
        OSD_LOG("Switching UI language to Korean");
        break;
      } else if (lang == "es") {
        current_lang = Language::SPANISH;
        OSD_LOG("Switching UI language to Spanish");
        break;
      } else if (lang == "fr") {
        current_lang = Language::FRENCH;
        OSD_LOG("Switching UI language to French");
        break;
      } else if (lang == "it") {
        current_lang = Language::ITALIAN;
        OSD_LOG("Switching UI language to Italian");
        break;
      } else if (lang == "de") {
        current_lang = Language::GERMAN;
        OSD_LOG("Switching UI language to German");
        break;
      }
    }
    SDL_free(locales);
  }

  // Open first available joystick
  OSD_LOG("Checking joysticks...");
  int num_joysticks;
  SDL_JoystickID *joysticks = SDL_GetJoysticks(&num_joysticks);
  if (joysticks) {
    OSD_LOG("Found %d joysticks", num_joysticks);
    for (int i = 0; i < num_joysticks; i++) {
      OSD_LOG("  [%d] id=%u name=%s", i, joysticks[i],
              SDL_GetJoystickNameForID(joysticks[i]));
    }
    if (num_joysticks > 0) {
      joystick = SDL_OpenJoystick(joysticks[0]);
      if (joystick) {
        OSD_LOG("Opened joystick[0]: %s axes=%d buttons=%d hats=%d",
                SDL_GetJoystickName(joystick),
                SDL_GetNumJoystickAxes(joystick),
                SDL_GetNumJoystickButtons(joystick),
                SDL_GetNumJoystickHats(joystick));
      } else {
        OSD_LOG("Opened joystick[0]: FAILED (%s)", SDL_GetError());
      }
    }
    SDL_free(joysticks);
  }

  // Base VM size is 640x400.
  // UI heights (Menu ~20px, Status ~24px) are constant regardless of VM scale.
  static const float scales[] = { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f };
  int scale_idx = config.window_scale_idx;
  if (scale_idx < 0 || scale_idx > 4) scale_idx = 2;
  float scale = scales[scale_idx];

  window_width = (int)(640 * scale);
  window_height = (int)(400 * scale) + 20 + 24; // Approximation for initial window

  OSD_LOG("Creating window %dx%d...", window_width, window_height);
  std::string title = APP_NAME_STRING " v" APP_VERSION_STRING;
  SDL_PropertiesID window_props = SDL_CreateProperties();
  SDL_SetStringProperty(window_props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title.c_str());
  SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, window_width);
  SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, window_height);
  SDL_SetBooleanProperty(window_props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
  if (window_position_supported() && config.window_pos_valid &&
      is_window_position_on_screen(config.window_pos_x, config.window_pos_y,
                                   window_width, window_height)) {
    OSD_LOG("Restoring window position %d,%d", config.window_pos_x, config.window_pos_y);
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_X_NUMBER, config.window_pos_x);
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, config.window_pos_y);
  } else {
    // Unknown, or on a monitor that's no longer connected.
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED);
    SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED);
  }
  window = SDL_CreateWindowWithProperties(window_props);
  SDL_DestroyProperties(window_props);
  if (!window) {
    OSD_LOG("SDL_CreateWindow FAILED: %s", SDL_GetError());
    return;
  }
  OSD_LOG("Window created: %p", (void*)window);
  remember_window_position();

  OSD_LOG("Creating renderer...");
  renderer = SDL_CreateRenderer(window, NULL);
  if (!renderer) {
    OSD_LOG("SDL_CreateRenderer FAILED: %s", SDL_GetError());
    return;
  }
  OSD_LOG("Renderer created: %p", (void*)renderer);

  applied_vsync_mode = config.full_speed ? 0 : 1;
  SDL_SetRenderVSync(renderer, applied_vsync_mode);

  OSD_LOG("Calling initialize_sound()...");
  initialize_sound(rate, samples);
  OSD_LOG("initialize_sound() done");

  OSD_LOG("Calling initialize_imgui()...");
  initialize_imgui();
  OSD_LOG("initialize_imgui() done, imgui_initialized=%d", imgui_initialized);
  initialize_mouse_icon();

  if (vm_screen_buffer) {
    set_vm_screen_size(640, 400, window_width, window_height, window_width, window_height);
  }
  OSD_LOG("initialize() completed");
}

void OSD::release() {
  // 録画中なら止めて、MP4 の変換が終わるまで待つ
  if (now_record_sound) stop_record_sound();
  if (now_record_video) stop_record_video();
  video_rec.wait();
  disable_mouse();
  destroy_debugger_window_now();
  release_state_thumbnails();
  release_mouse_icon();
  release_sound();
  release_imgui();
  if (joystick) {
    SDL_CloseJoystick(joystick);
    joystick = NULL;
  }
  if (vm_screen_buffer) {
    free(vm_screen_buffer);
    vm_screen_buffer = NULL;
  }
  if (screen_texture) {
    SDL_DestroyTexture(screen_texture);
    screen_texture = NULL;
  }
  if (filter_texture) {
    SDL_DestroyTexture(filter_texture);
    filter_texture = NULL;
  }
  if (renderer) {
    SDL_DestroyRenderer(renderer);
    renderer = NULL;
  }
  if (window) {
    SDL_DestroyWindow(window);
    window = NULL;
  }
  SDL_Quit();
}

void OSD::initialize_sound(int rate, int samples) {
  rate = normalize_sound_rate_hz(rate);
  samples = sanitize_sound_samples_for_rate(rate, samples);
  requested_audio_rate = rate;
  requested_audio_latency_ms = samples_to_latency_ms(rate, samples);
  if (!reconfigure_sound(rate, samples)) {
    fprintf(stderr, "OSD: initialize_sound failed (%d Hz, %d samples): %s\n",
            rate, samples, SDL_GetError());
    fflush(stderr);
  }
}

void OSD::release_sound() {
  if (audio_stream) {
    SDL_DestroyAudioStream(audio_stream);
    audio_stream = NULL;
  }
  audio_src_rate = 0;
  audio_dst_rate = 0;
  audio_paused_by_ui = false;
}

void OSD::update_sound(int *extra_frames) {
  if (!audio_stream || !vm) {
    if (extra_frames) *extra_frames = 0;
    return;
  }
  if (audio_paused_by_ui) {
    if (extra_frames) *extra_frames = 0;
    return;
  }

  if (SDL_AudioStreamDevicePaused(audio_stream)) {
    if (!SDL_ResumeAudioStreamDevice(audio_stream)) {
      if (extra_frames) {
        *extra_frames = 0;
      }
      return;
    }
  }

  // Keep audio playback speed aligned with CPU multiplier.
  float desired_ratio = 1.0f;
  if (!(emu ? emu->is_fast_forward() : config.full_speed)) {
    float mul = config.cpu_power;
    if (mul < 0.25f) mul = 1.0f;
    if (mul > 16.0f) mul = 16.0f;
    desired_ratio = mul;
  }

  if (audio_speed_ratio != desired_ratio) {
    if (SDL_SetAudioStreamFrequencyRatio(audio_stream, desired_ratio)) {
      // Clear backlog to prevent long stalls/glitches after speed changes.
      SDL_ClearAudioStream(audio_stream);
      audio_speed_ratio = desired_ratio;
    }
  }

  const int bytes_per_sample = 2 * (int)sizeof(uint16_t);
  const int block_bytes = sound_samples * bytes_per_sample;
  const int min_queued_bytes = block_bytes;
  const int target_queued_bytes = block_bytes * 2;
  const int max_queued_bytes = block_bytes * 3;
  int queued = SDL_GetAudioStreamQueued(audio_stream);
  if (queued < 0) {
    if (extra_frames) {
      *extra_frames = 0;
    }
    return;
  }
  int total_extra_frames = 0;

  // Keep sample timing stable on SDL3 path and let frequency-ratio handle speed.
  ((VM *)vm)->pc88event->set_sample_multi(0x1000);

  // If queue is already large enough, avoid generating more this turn.
  if (queued >= max_queued_bytes) {
    if (extra_frames) {
      *extra_frames = 0;
    }
    return;
  }

  auto push_audio_block = [&](int *produced_frames) -> bool {
    int local_frames = 0;
    uint16_t *buffer = vm->create_sound(&local_frames);
    if (!buffer) {
      return false;
    }
    record_audio_block(buffer, sound_samples);
    if (!SDL_PutAudioStreamData(audio_stream, buffer, block_bytes)) {
      return false;
    }
    if (produced_frames) {
      *produced_frames = local_frames;
    }
    return true;
  };

  int refill_count = 0;
  while (queued < target_queued_bytes && refill_count < 3) {
    int produced = 0;
    if (!push_audio_block(&produced)) {
      break;
    }
    total_extra_frames += produced;
    queued = SDL_GetAudioStreamQueued(audio_stream);
    if (queued >= max_queued_bytes) {
      break;
    }
    refill_count++;
  }

  // Ensure minimum buffering at startup or after device hiccups.
  while (queued < min_queued_bytes && refill_count < 3) {
    int produced = 0;
    if (!push_audio_block(&produced)) {
      break;
    }
    total_extra_frames += produced;
    queued = SDL_GetAudioStreamQueued(audio_stream);
    refill_count++;
  }

  if (extra_frames) {
    *extra_frames = total_extra_frames;
  }
}

void OSD::stop_sound() {
  if (audio_stream) {
    SDL_ClearAudioStream(audio_stream);
  }
}

bool OSD::reconfigure_sound(int rate, int samples) {
  rate = normalize_sound_rate_hz(rate);
  samples = sanitize_sound_samples_for_rate(rate, samples);

  SDL_AudioSpec spec = {};
  spec.channels = 2;
  spec.format = SDL_AUDIO_S16;
  spec.freq = rate;

  SDL_AudioStream *new_stream =
      SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL,
                                NULL);
  if (!new_stream) {
    fprintf(stderr, "OSD: SDL_OpenAudioDeviceStream failed: %s\n",
            SDL_GetError());
    fflush(stderr);
    return false;
  }

  (void)SDL_SetAudioStreamFrequencyRatio(new_stream, 1.0f);
  (void)SDL_SetAudioStreamGain(new_stream, config.master_volume / 100.0f);
  if (!SDL_ResumeAudioStreamDevice(new_stream)) {
    SDL_DestroyAudioStream(new_stream);
    return false;
  }

  SDL_AudioSpec src_spec = {};
  SDL_AudioSpec dst_spec = {};
  int src_rate = rate;
  int dst_rate = rate;
  if (SDL_GetAudioStreamFormat(new_stream, &src_spec, &dst_spec)) {
    if (src_spec.freq > 0) {
      src_rate = src_spec.freq;
    }
    if (dst_spec.freq > 0) {
      dst_rate = dst_spec.freq;
    }
  }

  // 録音・録画中のレート変更には追従しない（その場で止める）
  if (rate != sound_rate) {
    if (now_record_sound) stop_record_sound();
    if (now_record_video) stop_record_video();
  }

  SDL_AudioStream *old_stream = audio_stream;
  audio_stream = new_stream;
  sound_rate = rate;
  sound_samples = samples;
  audio_speed_ratio = 1.0f;
  audio_src_rate = src_rate;
  audio_dst_rate = dst_rate;

  if (old_stream) {
    SDL_DestroyAudioStream(old_stream);
  }

  // Keep UI pause semantics across stream reconfiguration.
  if (audio_paused_by_ui) {
    (void)SDL_PauseAudioStreamDevice(audio_stream);
  }
  return true;
}

void OSD::set_audio_pause_for_ui(bool pause) {
  if (audio_paused_by_ui == pause) {
    return;
  }
  audio_paused_by_ui = pause;
  if (!audio_stream) {
    return;
  }
  if (pause) {
    (void)SDL_PauseAudioStreamDevice(audio_stream);
  } else {
    SDL_ClearAudioStream(audio_stream);
    (void)SDL_ResumeAudioStreamDevice(audio_stream);
  }
}

void OSD::update_input() {
  // Decay temporary key-hold frames (KEY_KEEP_FRAMES semantics).
  for (int i = 1; i < 256; i++) {
    if (key_status[i] & 0x7f) {
      key_status[i] = (key_status[i] & 0x80) | ((key_status[i] & 0x7f) - 1);
      if (key_status[i] == 0 && vm) {
        vm->key_up(i);
      }
    }
  }

  SDL_Event event;
  ImGuiIO &io = ImGui::GetIO();
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_EVENT_QUIT) {
      remember_window_position();
      terminated = true;
      continue;
    }

    // The debugger console lives in its own SDL_Window/ImGui context (see
    // debugger_window / draw_debugger_window()). Route its events there
    // instead of into the main context, and never let them reach the
    // emulated PC-88 keyboard/mouse handling below. SDL_GetWindowFromEvent()
    // returns NULL for event types with no associated window (and for
    // events belonging to the main window), so this correctly covers every
    // event type -- including ones a hand-picked case list would miss,
    // like SDL_EVENT_DROP_FILE (dropping a disk image on the debugger
    // window must not be treated as a drop on the main window).
    if (debugger_window && SDL_GetWindowFromEvent(&event) == debugger_window) {
      if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        if (emu)
          emu->close_debugger();
      } else {
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
          // A held Escape's KEY_UP may never reach this window once it
          // loses focus; don't leave the debugger's Go-interrupt check
          // stuck seeing Escape as permanently held.
          debugger_console_escape_down.store(false);
        }
        ImGuiContext *saved_ctx = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(debugger_imgui_ctx);
        ImGui_ImplSDL3_ProcessEvent(&event);
        ImGui::SetCurrentContext(saved_ctx);
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
          if (event.key.key == SDLK_ESCAPE)
            debugger_console_escape_down.store(event.type == SDL_EVENT_KEY_DOWN);
        }
      }
      continue;
    }

    // Record actual pointer input before ImGui gets a chance to consume it.
    // Merely hovering a UI item must not keep the fullscreen UI visible.
    const bool pointer_moved =
        event.type == SDL_EVENT_MOUSE_MOTION &&
        (event.motion.xrel != 0.0f || event.motion.yrel != 0.0f);
    const bool pointer_clicked =
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
        event.type == SDL_EVENT_MOUSE_BUTTON_UP;
    if (!mouse_enabled &&
        (pointer_moved || pointer_clicked ||
         event.type == SDL_EVENT_MOUSE_WHEEL)) {
      last_ui_interaction_tick = SDL_GetTicks();
    }
    ImGui_ImplSDL3_ProcessEvent(&event);
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      disable_mouse();
      clear_all_pressed_keys();
    }
    if (event.type == SDL_EVENT_WINDOW_MOVED) {
      remember_window_position();
    }
    if (event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
      window_pos_tracking_suspended = false;
    }
    if (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) {
      // Start the inactivity period after the asynchronous fullscreen
      // transition, rather than relying on the menu click that requested it.
      last_ui_interaction_tick = SDL_GetTicks();
    }
    if (event.type == SDL_EVENT_DROP_FILE) {
      if (event.drop.data) {
        pending_dd_path = event.drop.data;
      }
    }
    const bool is_key_event =
        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP);
    // Joystick-to-Key turns these into synthetic key presses, so they must
    // keep flowing the same way real key events do -- otherwise merely
    // hovering the menu bar (which sets io.WantCaptureMouse) would silently
    // swallow all gamepad input until the view is clicked again.
    const bool is_joystick_event =
        (event.type == SDL_EVENT_JOYSTICK_AXIS_MOTION ||
         event.type == SDL_EVENT_JOYSTICK_HAT_MOTION ||
         event.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN ||
         event.type == SDL_EVENT_JOYSTICK_BUTTON_UP ||
         event.type == SDL_EVENT_JOYSTICK_ADDED ||
         event.type == SDL_EVENT_JOYSTICK_REMOVED);
    const bool block_vm_keydown =
        ui_interacting;

    // Let ImGui capture non-key events, but keep key events flowing for
    // key-state synchronization (especially KEY_UP).
    if ((io.WantCaptureMouse || io.WantCaptureKeyboard) && !is_key_event &&
        !is_joystick_event) {
      continue;
    }
    handle_event(event, block_vm_keydown);
  }
}

namespace {
// Joystick-to-Key: fixed default mapping, not user-configurable.
// D-pad and right stick follow the host's cursor-as-numpad setting the
// same way the physical cursor keys do; the left stick is always numpad.
// Buttons 0-3 -> Z / X / Space / Return.
constexpr int kArrowUp = 0x26;
constexpr int kArrowDown = 0x28;
constexpr int kArrowLeft = 0x25;
constexpr int kArrowRight = 0x27;
constexpr int kNumpadUp = 0x68;
constexpr int kNumpadDown = 0x62;
constexpr int kNumpadLeft = 0x64;
constexpr int kNumpadRight = 0x66;
constexpr int kJoyKeyBtn[4] = {'Z', 'X', 0x20 /* Space */, 0x0D /* Return */};

// Stick travel, out of 32767, that presses a direction, and the smaller travel
// below which a pressed one is released. The gap stops a stick resting near
// the threshold from chattering.
constexpr int kStickPress = 16384;
constexpr int kStickRelease = 10922;

void update_stick_axis(uint8_t &dir, int value, uint8_t negative_bit, uint8_t positive_bit) {
  const auto update = [&dir](int travel, uint8_t bit) {
    if (travel > ((dir & bit) ? kStickRelease : kStickPress)) dir |= bit;
    else dir &= ~bit;
  };
  update(-value, negative_bit);
  update(value, positive_bit);
}
} // namespace

void OSD::joykey_apply(int vk, bool pressed, bool block_vm_keydown) {
  if (vk <= 0 || vk >= 256) return;
  if (pressed == joykey_held[vk]) return;
  joykey_held[vk] = pressed;
  // The physical keyboard still holds this key; its key-up releases it.
  if (!pressed && key_physical_held[vk]) return;
  const bool was_down = ((key_status[vk] & 0x80) != 0);
  if (pressed == was_down) return;
  OSD_LOG("Joystick-to-Key: vk=0x%02x %s (vm=%p block=%d)", vk,
          pressed ? "down" : "up", (void *)vm, block_vm_keydown);
  if (pressed) {
    key_status[vk] = 0x80;
    if (vm && !block_vm_keydown) {
      vm->key_down(vk, false);
    }
  } else {
    key_status[vk] = 0;
    if (vm) {
      vm->key_up(vk);
    }
  }
}

void OSD::joykey_update_direction(bool block_vm_keydown) {
  // D-pad targets arrow keys or numpad depending on the existing host
  // setting (like the physical cursor keys do); the left stick always
  // targets numpad, and the right stick always targets arrow keys.
  const bool numpad = config.cursor_as_numpad;
  uint8_t arrow_dir = (numpad ? 0 : joykey_hat_dir) | joykey_rstick_dir;
  uint8_t numpad_dir = (numpad ? joykey_hat_dir : 0) | joykey_lstick_dir;

  joykey_apply(kArrowUp, (arrow_dir & 0x01) != 0, block_vm_keydown);
  joykey_apply(kArrowDown, (arrow_dir & 0x02) != 0, block_vm_keydown);
  joykey_apply(kArrowLeft, (arrow_dir & 0x04) != 0, block_vm_keydown);
  joykey_apply(kArrowRight, (arrow_dir & 0x08) != 0, block_vm_keydown);

  joykey_apply(kNumpadUp, (numpad_dir & 0x01) != 0, block_vm_keydown);
  joykey_apply(kNumpadDown, (numpad_dir & 0x02) != 0, block_vm_keydown);
  joykey_apply(kNumpadLeft, (numpad_dir & 0x04) != 0, block_vm_keydown);
  joykey_apply(kNumpadRight, (numpad_dir & 0x08) != 0, block_vm_keydown);
}

void OSD::handle_event(const SDL_Event &event, bool block_vm_keydown) {
  if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
    bool down = (event.type == SDL_EVENT_KEY_DOWN);
    if (event.key.scancode == SDL_SCANCODE_F12 && mouse_enabled) {
      if (down) {
        disable_mouse();
        show_menu = true;
        last_ui_interaction_tick = SDL_GetTicks();
      }
      return;
    }
    int vk = 0;
    switch (event.key.scancode) {
    case SDL_SCANCODE_ESCAPE: vk = 0x1B; break;
    case SDL_SCANCODE_RETURN: vk = 0x0D; break;
    case SDL_SCANCODE_SPACE: vk = 0x20; break;
    case SDL_SCANCODE_BACKSPACE: vk = 0x08; break;
    case SDL_SCANCODE_TAB: vk = 0x09; break;
    case SDL_SCANCODE_INSERT: vk = 0x2D; break;
    case SDL_SCANCODE_DELETE: vk = 0x2E; break;
    case SDL_SCANCODE_PAGEUP: vk = 0x21; break; // PC-8801 ROLL UP
    case SDL_SCANCODE_PAGEDOWN: vk = 0x22; break; // PC-8801 ROLL DOWN
    case SDL_SCANCODE_END: vk = 0x23; break;
    case SDL_SCANCODE_HOME: vk = 0x24; break;
    case SDL_SCANCODE_LEFT: vk = config.cursor_as_numpad ? 0x64 : 0x25; break;
    case SDL_SCANCODE_UP: vk = config.cursor_as_numpad ? 0x68 : 0x26; break;
    case SDL_SCANCODE_RIGHT: vk = config.cursor_as_numpad ? 0x66 : 0x27; break;
    case SDL_SCANCODE_DOWN: vk = config.cursor_as_numpad ? 0x62 : 0x28; break;
    case SDL_SCANCODE_0: vk = config.digit_as_numpad ? 0x60 : '0'; break;
    case SDL_SCANCODE_1: vk = config.digit_as_numpad ? 0x61 : '1'; break;
    case SDL_SCANCODE_2: vk = config.digit_as_numpad ? 0x62 : '2'; break;
    case SDL_SCANCODE_3: vk = config.digit_as_numpad ? 0x63 : '3'; break;
    case SDL_SCANCODE_4: vk = config.digit_as_numpad ? 0x64 : '4'; break;
    case SDL_SCANCODE_5: vk = config.digit_as_numpad ? 0x65 : '5'; break;
    case SDL_SCANCODE_6: vk = config.digit_as_numpad ? 0x66 : '6'; break;
    case SDL_SCANCODE_7: vk = config.digit_as_numpad ? 0x67 : '7'; break;
    case SDL_SCANCODE_8: vk = config.digit_as_numpad ? 0x68 : '8'; break;
    case SDL_SCANCODE_9: vk = config.digit_as_numpad ? 0x69 : '9'; break;
    case SDL_SCANCODE_KP_0: vk = 0x60; break;
    case SDL_SCANCODE_KP_1: vk = 0x61; break;
    case SDL_SCANCODE_KP_2: vk = 0x62; break;
    case SDL_SCANCODE_KP_3: vk = 0x63; break;
    case SDL_SCANCODE_KP_4: vk = 0x64; break;
    case SDL_SCANCODE_KP_5: vk = 0x65; break;
    case SDL_SCANCODE_KP_6: vk = 0x66; break;
    case SDL_SCANCODE_KP_7: vk = 0x67; break;
    case SDL_SCANCODE_KP_8: vk = 0x68; break;
    case SDL_SCANCODE_KP_9: vk = 0x69; break;
    case SDL_SCANCODE_KP_MULTIPLY: vk = 0x6A; break;
    case SDL_SCANCODE_KP_PLUS: vk = 0x6B; break;
    case SDL_SCANCODE_KP_MINUS: vk = 0x6D; break;
    case SDL_SCANCODE_KP_PERIOD: vk = 0x6E; break;
    case SDL_SCANCODE_KP_DECIMAL: vk = 0x6E; break;
    case SDL_SCANCODE_KP_DIVIDE: vk = 0x6F; break;
    case SDL_SCANCODE_KP_ENTER: vk = 0x0D; break;
    case SDL_SCANCODE_KP_EQUALS: vk = 0x92; break;
    case SDL_SCANCODE_A: vk = 'A'; break;
    case SDL_SCANCODE_B: vk = 'B'; break;
    case SDL_SCANCODE_C: vk = 'C'; break;
    case SDL_SCANCODE_D: vk = 'D'; break;
    case SDL_SCANCODE_E: vk = 'E'; break;
    case SDL_SCANCODE_F: vk = 'F'; break;
    case SDL_SCANCODE_G: vk = 'G'; break;
    case SDL_SCANCODE_H: vk = 'H'; break;
    case SDL_SCANCODE_I: vk = 'I'; break;
    case SDL_SCANCODE_J: vk = 'J'; break;
    case SDL_SCANCODE_K: vk = 'K'; break;
    case SDL_SCANCODE_L: vk = 'L'; break;
    case SDL_SCANCODE_M: vk = 'M'; break;
    case SDL_SCANCODE_N: vk = 'N'; break;
    case SDL_SCANCODE_O: vk = 'O'; break;
    case SDL_SCANCODE_P: vk = 'P'; break;
    case SDL_SCANCODE_Q: vk = 'Q'; break;
    case SDL_SCANCODE_R: vk = 'R'; break;
    case SDL_SCANCODE_S: vk = 'S'; break;
    case SDL_SCANCODE_T: vk = 'T'; break;
    case SDL_SCANCODE_U: vk = 'U'; break;
    case SDL_SCANCODE_V: vk = 'V'; break;
    case SDL_SCANCODE_W: vk = 'W'; break;
    case SDL_SCANCODE_X: vk = 'X'; break;
    case SDL_SCANCODE_Y: vk = 'Y'; break;
    case SDL_SCANCODE_Z: vk = 'Z'; break;
    case SDL_SCANCODE_F1: vk = 0x70; break;
    case SDL_SCANCODE_F2: vk = 0x71; break;
    case SDL_SCANCODE_F3: vk = 0x72; break;
    case SDL_SCANCODE_F4: vk = 0x73; break;
    case SDL_SCANCODE_F5: vk = 0x74; break;
    case SDL_SCANCODE_F6: vk = 0x75; break;
    case SDL_SCANCODE_F7: vk = 0x76; break;
    case SDL_SCANCODE_F8: vk = 0x77; break;
    case SDL_SCANCODE_F9: vk = 0x78; break;
    case SDL_SCANCODE_F10: vk = 0x79; break;
    case SDL_SCANCODE_F11: vk = 0x7A; break;
    case SDL_SCANCODE_F12:
      if (down) show_menu = !show_menu;
      vk = 0x7B;
      break;
    case SDL_SCANCODE_LSHIFT: vk = 0x10; break;
    case SDL_SCANCODE_RSHIFT: vk = 0x10; break;
    case SDL_SCANCODE_LCTRL: vk = 0x11; break;
    case SDL_SCANCODE_RCTRL: vk = 0x11; break;
    case SDL_SCANCODE_LALT: vk = 0x12; break;
    case SDL_SCANCODE_RALT: vk = 0x12; break;
    // These OEM-symbol keys are keyed by physical position (SDL scancode),
    // not by legend, so the VK chosen for each position must match whichever
    // keyboard the player actually has -- a JIS keyboard prints different
    // symbols on these keys than a US one. config.jis_keyboard (Host->Input
    // menu) picks which legend set applies; see key_table in pc88.cpp for
    // what each VK means on the emulated PC-8801 keyboard.
    case SDL_SCANCODE_SEMICOLON: vk = 0xBB; break;
    case SDL_SCANCODE_EQUALS: vk = 0xDE; break;
    case SDL_SCANCODE_COMMA: vk = 0xBC; break;
    case SDL_SCANCODE_MINUS: vk = 0xBD; break;
    case SDL_SCANCODE_PERIOD: vk = 0xBE; break;
    case SDL_SCANCODE_SLASH: vk = 0xBF; break;
    case SDL_SCANCODE_GRAVE: vk = config.jis_keyboard ? 0 : 0xC0; break;
    case SDL_SCANCODE_LEFTBRACKET: vk = config.jis_keyboard ? 0xC0 : 0xDB; break;
    case SDL_SCANCODE_BACKSLASH: vk = config.jis_keyboard ? 0xDD : 0xDC; break;
    case SDL_SCANCODE_RIGHTBRACKET: vk = config.jis_keyboard ? 0xDB : 0xDD; break;
    case SDL_SCANCODE_APOSTROPHE: vk = 0xBA; break;
    // JIS-only physical keys that a US keyboard simply doesn't have.
    case SDL_SCANCODE_INTERNATIONAL3: vk = 0xDC; break; // Yen
    case SDL_SCANCODE_INTERNATIONAL1: vk = 0xE2; break; // \ (ろ)
    case SDL_SCANCODE_INTERNATIONAL4: vk = 0x1C; break; // Henkan (VK_CONVERT)
    case SDL_SCANCODE_INTERNATIONAL5: vk = 0x1D; break; // Muhenkan (VK_NONCONVERT)
    case SDL_SCANCODE_LANG1: vk = 0x19; break; // Kana
    default: break;
    }
    // Repeats and the key-up use the vk of the key-down, so changing a key
    // mapping option while a key is held can't leave the old vk stuck.
    if (event.key.scancode < SDL_SCANCODE_COUNT) {
      uint8_t &pressed_vk = key_pressed_vk[event.key.scancode];
      if ((!down || event.key.repeat) && pressed_vk != 0) vk = pressed_vk;
      pressed_vk = down ? (uint8_t)vk : 0;
    }
    // ASCII code for the romaji-to-kana engine (EMU::key_char), which needs
    // the actual typed character rather than the VK-style code used above.
    int ch = 0;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') ||
        vk == 0x08 || vk == 0x09 || vk == 0x0D || vk == 0x1B || vk == 0x20) {
      ch = vk;
    } else if (config.digit_as_numpad &&
               (event.key.scancode == SDL_SCANCODE_0 ||
                event.key.scancode == SDL_SCANCODE_1 ||
                event.key.scancode == SDL_SCANCODE_2 ||
                event.key.scancode == SDL_SCANCODE_3 ||
                event.key.scancode == SDL_SCANCODE_4 ||
                event.key.scancode == SDL_SCANCODE_5 ||
                event.key.scancode == SDL_SCANCODE_6 ||
                event.key.scancode == SDL_SCANCODE_7 ||
                event.key.scancode == SDL_SCANCODE_8 ||
                event.key.scancode == SDL_SCANCODE_9)) {
      // config.digit_as_numpad remaps the top-row '0'-'9' scancodes to
      // numpad VK codes above; recover the digit so it still reaches the
      // romaji engine. Scoped to those scancodes (not SDL_SCANCODE_KP_*,
      // which share the same VK range) so a genuine physical numpad press
      // isn't misread as a typed digit character.
      ch = '0' + (vk - 0x60);
    } else {
      switch (event.key.scancode) {
      case SDL_SCANCODE_SEMICOLON: ch = ';'; break;
      case SDL_SCANCODE_EQUALS: ch = '^'; break;
      case SDL_SCANCODE_GRAVE: ch = config.jis_keyboard ? 0 : '`'; break;
      case SDL_SCANCODE_LEFTBRACKET: ch = config.jis_keyboard ? '@' : '['; break;
      case SDL_SCANCODE_BACKSLASH: ch = config.jis_keyboard ? ']' : '\\'; break;
      case SDL_SCANCODE_RIGHTBRACKET: ch = config.jis_keyboard ? '[' : ']'; break;
      case SDL_SCANCODE_APOSTROPHE: ch = ':'; break;
      case SDL_SCANCODE_MINUS: ch = '-'; break;
      case SDL_SCANCODE_COMMA: ch = ','; break;
      case SDL_SCANCODE_PERIOD: ch = '.'; break;
      case SDL_SCANCODE_SLASH: ch = '/'; break;
      default: break;
      }
    }
    if (vk > 0 && vk < 256) {
      // Decide once, on the initial (non-repeat) key-down, whether this
      // physical key's whole press-hold-release lifecycle routes through
      // EMU's romaji-to-kana engine, and stick with that choice for its
      // matching repeat/key-up events. Re-reading config.romaji_to_kana on
      // every event would let a mid-hold menu toggle split one physical
      // press across both paths (e.g. key-down raw, key-up translated, or
      // vice versa), desyncing key_status or leaking an untranslated key.
      if (down && !event.key.repeat) {
        key_romaji_active[vk] = (vm && emu && config.romaji_to_kana);
      }
      if (key_romaji_active[vk]) {
        // The VM polls this OSD's key_status buffer directly every frame
        // (see PC88::event_frame's memcpy of emu->get_key_buffer()), so a
        // physical key must never touch key_status here: otherwise it would
        // reach the VM as a raw keystroke regardless of what EMU::key_down
        // decides. Everything instead flows through EMU's auto-key/romaji
        // engine, which drives the VM itself via key_down_native/up_native.
        if (down) {
          if (!block_vm_keydown) {
            emu->key_down(vk, false, event.key.repeat != 0);
            // Only the initial press feeds the romaji engine: auto-key
            // playback is much slower than OS key-repeat, so translating
            // every repeat tick would queue a backlog that keeps "typing"
            // long after the key is released.
            if (!event.key.repeat && ch != 0) {
              emu->key_char((char)ch);
            }
          }
        } else {
          // Key-up is never blocked (unlike key-down), so EMU's
          // shift_pressed tracking can't get stuck if a menu/dialog was
          // open at the moment the key was released.
          emu->key_up(vk, false);
        }
      } else {
        const bool was_down = ((key_status[vk] & 0x80) != 0);
        if (vk == 0x10 && emu) {
          // Keep EMU's shift_pressed in sync with the physical Shift key
          // even when Shift itself isn't routed through the romaji path,
          // so a later nav-key auto-key sequence -- typed while
          // config.romaji_to_kana may since have changed -- still sees
          // the correct modifier instead of a stale "not held" state.
          if (down) {
            emu->key_down(vk, false, event.key.repeat != 0);
          } else {
            emu->key_up(vk, false);
          }
        }
        key_physical_held[vk] = down;
        // The gamepad still holds this key; joykey_apply() releases it.
        if (!down && joykey_held[vk]) return;
        if (vm) {
          if (down) {
            key_status[vk] = 0x80;
            if (!block_vm_keydown && (!was_down || event.key.repeat != 0)) {
              vm->key_down(vk, event.key.repeat != 0);
            }
          } else {
            if (key_status[vk] == 0) {
              return;
            }
            if ((key_status[vk] &= 0x7f) != 0) {
              return;
            }
            vm->key_up(vk);
          }
        } else {
          if (down) {
            key_status[vk] = 0x80;
          } else {
            key_status[vk] &= 0x7f;
          }
        }
      }
    }
  } else if (event.type == SDL_EVENT_JOYSTICK_AXIS_MOTION) {
    // Joystick-to-Key: left stick is axes 0/1, right stick is axes 2/3
    // (standard SDL gamepad axis order).
    if (event.jaxis.axis == 0) { // Left stick X
      update_stick_axis(joykey_lstick_dir, event.jaxis.value, 0x04, 0x08);
      joykey_update_direction(block_vm_keydown);
    } else if (event.jaxis.axis == 1) { // Left stick Y
      update_stick_axis(joykey_lstick_dir, event.jaxis.value, 0x01, 0x02);
      joykey_update_direction(block_vm_keydown);
    } else if (event.jaxis.axis == 2) { // Right stick X
      update_stick_axis(joykey_rstick_dir, event.jaxis.value, 0x04, 0x08);
      joykey_update_direction(block_vm_keydown);
    } else if (event.jaxis.axis == 3) { // Right stick Y
      update_stick_axis(joykey_rstick_dir, event.jaxis.value, 0x01, 0x02);
      joykey_update_direction(block_vm_keydown);
    }
  } else if (event.type == SDL_EVENT_JOYSTICK_HAT_MOTION) {
    // Many gamepads report the D-pad as a hat rather than an axis pair.
    if (event.jhat.hat == 0) {
      uint8_t hat = event.jhat.value;
      joykey_hat_dir = 0;
      if (hat & SDL_HAT_UP) joykey_hat_dir |= 0x01;
      if (hat & SDL_HAT_DOWN) joykey_hat_dir |= 0x02;
      if (hat & SDL_HAT_LEFT) joykey_hat_dir |= 0x04;
      if (hat & SDL_HAT_RIGHT) joykey_hat_dir |= 0x08;
      joykey_update_direction(block_vm_keydown);
    }
  } else if (event.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN || event.type == SDL_EVENT_JOYSTICK_BUTTON_UP) {
    // Joystick-to-Key: only the first four buttons are mapped
    // (Z / X / Space / Return), the fixed default assignment -- there is
    // no button configuration.
    int button = event.jbutton.button;
    bool pressed = (event.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN);
    OSD_LOG("Joystick button %d %s", button, pressed ? "down" : "up");
    if (button >= 0 && button < 4) {
      joykey_btn[button] = pressed;
      joykey_apply(kJoyKeyBtn[button], pressed, block_vm_keydown);
    }
  } else if (event.type == SDL_EVENT_JOYSTICK_ADDED) {
    // Hot-plug: open the first controller if none is active yet.
    OSD_LOG("Joystick added: id=%u", event.jdevice.which);
    if (!joystick) {
      joystick = SDL_OpenJoystick(event.jdevice.which);
      OSD_LOG("Joystick open %s: %s",
              joystick ? "succeeded" : "FAILED",
              joystick ? SDL_GetJoystickName(joystick) : SDL_GetError());
    }
  } else if (event.type == SDL_EVENT_JOYSTICK_REMOVED) {
    if (joystick && SDL_GetJoystickID(joystick) == event.jdevice.which) {
      SDL_CloseJoystick(joystick);
      joystick = NULL;
      // Release any keys the departing controller was holding.
      joykey_hat_dir = 0;
      joykey_lstick_dir = 0;
      joykey_rstick_dir = 0;
      joykey_update_direction(block_vm_keydown);
      for (int i = 0; i < 4; i++) {
        if (joykey_btn[i]) {
          joykey_btn[i] = false;
          joykey_apply(kJoyKeyBtn[i], false, block_vm_keydown);
        }
      }
    }
  } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
    if (mouse_enabled) {
      const double sensitivity = config.mouse_sensitivity / 100.0;
      const double scaled_x = event.motion.xrel * sensitivity + mouse_remainder_x;
      const double scaled_y = event.motion.yrel * sensitivity + mouse_remainder_y;
      const int32_t whole_x = (int32_t)scaled_x;
      const int32_t whole_y = (int32_t)scaled_y;
      mouse_status[0] += whole_x;
      mouse_status[1] += whole_y;
      mouse_remainder_x = scaled_x - whole_x;
      mouse_remainder_y = scaled_y - whole_y;
    }
  } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    bool down = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
    if (!mouse_enabled) {
      if (down && event.button.button == SDL_BUTTON_LEFT &&
          config.mouse_enabled && vm_screen_rect_valid &&
          event.button.x >= vm_screen_rect.x &&
          event.button.x < vm_screen_rect.x + vm_screen_rect.w &&
          event.button.y >= vm_screen_rect.y &&
          event.button.y < vm_screen_rect.y + vm_screen_rect.h) {
        enable_mouse();
      }
      return;
    }
    if (event.button.button == SDL_BUTTON_LEFT) {
      if (down) mouse_status[2] |= 0x01;
      else mouse_status[2] &= ~0x01;
    } else if (event.button.button == SDL_BUTTON_RIGHT) {
      if (down) mouse_status[2] |= 0x02;
      else mouse_status[2] &= ~0x02;
    }
  }
}

void OSD::clear_mouse_state() {
  mouse_status[0] = 0;
  mouse_status[1] = 0;
  mouse_status[2] = 0;
  mouse_status[3] = 0;
  mouse_remainder_x = 0;
  mouse_remainder_y = 0;
}

void OSD::enable_mouse() {
  if (mouse_enabled || !window || !config.mouse_enabled) return;
  clear_mouse_state();
  if (SDL_SetWindowRelativeMouseMode(window, true)) {
    mouse_enabled = true;
  } else {
    OSD_LOG("Failed to enable relative mouse mode: %s", SDL_GetError());
  }
}

void OSD::disable_mouse() {
  if (mouse_enabled && window) {
    if (!SDL_SetWindowRelativeMouseMode(window, false)) {
      OSD_LOG("Failed to disable relative mouse mode: %s", SDL_GetError());
    }
  }
  mouse_enabled = false;
  clear_mouse_state();
  if (window) SDL_ShowCursor();
}

void OSD::toggle_mouse() {
  if (mouse_enabled) disable_mouse();
  else enable_mouse();
}

void OSD::consume_mouse_delta(int32_t &dx, int32_t &dy) {
  dx = mouse_status[0];
  dy = mouse_status[1];
  mouse_status[0] = 0;
  mouse_status[1] = 0;
}

void OSD::clear_all_pressed_keys() {
  if (emu) {
    // Release any key EMU still thinks is held via the romaji path (e.g.
    // Shift, tracked internally as EMU::shift_pressed) before the latch
    // that routed it there is wiped out below.
    for (int code = 1; code < 256; code++) {
      if (key_romaji_active[code]) {
        emu->key_up(code, false);
      }
    }
    if (config.romaji_to_kana) {
      // Flush any in-progress romaji composition and release the kana
      // lock, so it doesn't bleed into the next input after focus loss or
      // opening a menu mid-composition.
      emu->key_char(0);
    }
  }
  memset(key_romaji_active, 0, sizeof(key_romaji_active));
  // Forget any joystick-to-key state too, so an unmoved controller doesn't
  // silently resume a key it never released a fresh event for.
  joykey_hat_dir = 0;
  joykey_lstick_dir = 0;
  joykey_rstick_dir = 0;
  memset(joykey_held, 0, sizeof(joykey_held));
  memset(key_physical_held, 0, sizeof(key_physical_held));
  memset(joykey_btn, 0, sizeof(joykey_btn));
  if (!vm) {
    memset(key_status, 0, sizeof(key_status));
    return;
  }
  for (int code = 1; code < 256; code++) {
    if (key_status[code] & 0x80) {
      vm->key_up(code);
    }
    key_status[code] = 0;
  }
}

void OSD::key_down(int code, bool extended, bool repeat) {
  if (code > 0 && code < 256) {
    bool was_down = ((key_status[code] & 0x80) != 0);
    key_status[code] = 0x80;
    if (vm && (!was_down || repeat)) {
      vm->key_down(code, repeat);
    }
  }
}

void OSD::key_up(int code, bool extended) {
  if (code > 0 && code < 256) {
    if (key_status[code] == 0) {
      return;
    }
    if ((key_status[code] &= 0x7f) != 0) {
      return;
    }
    if (vm) {
      vm->key_up(code);
    }
  }
}

void OSD::key_down_native(int code, bool extended) {
  if (code > 0 && code < 256) {
    key_status[code] = 0x80;
    if (vm) {
      vm->key_down(code, false);
    }
  }
}

void OSD::key_up_native(int code) {
  if (code > 0 && code < 256) {
    if (key_status[code] == 0) {
      return;
    }
    if ((key_status[code] &= 0x7f) != 0) {
      return;
    }
    if (vm) {
      vm->key_up(code);
    }
  }
}

void OSD::set_vm_screen_size(int screen_width, int screen_height,
                             int window_width, int window_height,
                             int window_width_aspect,
                             int window_height_aspect) {
  if (vm_screen_width == screen_width && vm_screen_height == screen_height &&
      vm_screen_buffer != NULL && screen_texture != NULL) {
    return;
  }

  if (vm_screen_width != screen_width || vm_screen_height != screen_height || vm_screen_buffer == NULL) {
    // 録画中の画面サイズ変更には追従しない（その場で止める）
    if (now_record_video) stop_record_video();
    if (vm_screen_buffer) {
      free(vm_screen_buffer);
    }
    vm_screen_buffer =
        (scrntype_t *)malloc(screen_width * screen_height * sizeof(scrntype_t));
    vm_screen_width = screen_width;
    vm_screen_height = screen_height;
    memset(vm_screen_buffer, 0,
           screen_width * screen_height * sizeof(scrntype_t));
  }

  if (renderer) {
    if (screen_texture) {
      SDL_DestroyTexture(screen_texture);
    }
    screen_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
                                       SDL_TEXTUREACCESS_STREAMING, screen_width,
                                       screen_height);
  }
}

bool OSD::window_position_supported() const {
  // Wayland clients can neither query nor choose their global position.
  const char *driver = SDL_GetCurrentVideoDriver();
  return !(driver && SDL_strcmp(driver, "wayland") == 0);
}

bool OSD::is_window_position_on_screen(int x, int y, int w, int h) const {
  // Require the top edge (where the title bar is) and a reasonable part of
  // the window to fall inside some display's usable area, so a position saved
  // on a since-disconnected monitor doesn't leave the window unreachable.
  const int min_visible_w = SDL_min(w, 100);
  const int min_visible_h = SDL_min(h, 50);
  int count = 0;
  SDL_DisplayID *displays = SDL_GetDisplays(&count);
  if (!displays) return false;
  bool visible = false;
  for (int i = 0; i < count && !visible; i++) {
    SDL_Rect bounds;
    if (!SDL_GetDisplayUsableBounds(displays[i], &bounds)) continue;
    const SDL_Rect win_rect = { x, y, w, h };
    SDL_Rect overlap;
    if (y >= bounds.y && y < bounds.y + bounds.h &&
        SDL_GetRectIntersection(&win_rect, &bounds, &overlap) &&
        overlap.w >= min_visible_w && overlap.h >= min_visible_h) {
      visible = true;
    }
  }
  SDL_free(displays);
  return visible;
}

void OSD::remember_window_position() {
  if (!window || !window_position_supported() || window_pos_tracking_suspended)
    return;
  const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
  if (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))
    return;
  int x, y;
  if (!SDL_GetWindowPosition(window, &x, &y)) return;
  config.window_pos_x = x;
  config.window_pos_y = y;
  config.window_pos_valid = true;
}

void OSD::request_fullscreen(bool enable) {
  if (!window) return;
  if (enable) {
    remember_window_position();
    window_pos_tracking_suspended = true;
  }
  if (!SDL_SetWindowFullscreen(window, enable))
    window_pos_tracking_suspended = false;
}

void OSD::set_host_window_size(int width, int height, bool window_mode) {
  // Set window size
}

void OSD::set_vm_screen_lines(int lines) {
  // PC-8801 always expects 400 lines output (either native or doubled 200 lines)
  int height = (lines <= 200) ? 400 : lines;
  set_vm_screen_size(640, height, 640, height, 640, height);
}

void OSD::update_window_scale() {
  if (!window) return;
  static const float scales[] = { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f };
  int idx = config.window_scale_idx;
  if (idx < 0 || idx > 4) idx = 2;
  float scale = scales[idx];

  // Get current UI heights (they are not scaled)
  float menu_height = show_menu ? 20.0f : 0.0f; // Approx before frame
  float status_height = 24.0f;

  window_width = (int)(640 * scale);
  window_height = (int)(400 * scale + menu_height + status_height);

  SDL_SetWindowSize(window, window_width, window_height);
}

// RGB filter, ported from the original win32 osd_screen.cpp
// (apply_rgb_filter_x{1,2,3}_y{1,2,3}). Each VM pixel becomes px x py host
// pixels: R/G/B stripes at x3, a bright/dim pair at x2, a softened pixel at
// x1, with a slight horizontal blur from the neighbours. The last line(s) of
// each row are dimmed like the gap between CRT scanlines, except where the VM
// set alpha (pc88.cpp marks text pixels that way) so text stays sharp.
// skip_line means the VM drew each 200-line row twice; only the even copy is
// read and its output rows are doubled, as in the original.
#define RGBF_BRIGHT(v) (((v) * 180) >> 8)
#define RGBF_DIM(v) (((((v) * 3) >> 3) * 180) >> 8)
static const int RGB_FILTER_MAX_WIDTH = 2048;

static void apply_rgb_filter(const scrntype_t *src_buf, int sw, int sh,
                             bool skip_line, int px, int py,
                             scrntype_t *dst_buf) {
  static uint8_t r0[RGB_FILTER_MAX_WIDTH + 2], g0[RGB_FILTER_MAX_WIDTH + 2],
      b0[RGB_FILTER_MAX_WIDTH + 2], t0[RGB_FILTER_MAX_WIDTH + 2];
  static uint8_t r1[RGB_FILTER_MAX_WIDTH + 2], g1[RGB_FILTER_MAX_WIDTH + 2],
      b1[RGB_FILTER_MAX_WIDTH + 2];
  // Edge pixels have no neighbour outside the screen.
  r1[0] = g1[0] = b1[0] = 0;
  r1[sw + 1] = g1[sw + 1] = b1[sw + 1] = 0;

  const int dw = sw * px;
  const int src_step = skip_line ? 2 : 1;
  const int rows = skip_line ? py * 2 : py;
  // Dimmed rows at the bottom of each output group (the original's choice).
  const int dim_rows = skip_line ? (py == 3 ? 2 : 1) : (py >= 2 ? 1 : 0);

  for (int y = 0, yy = 0; y + src_step <= sh; y += src_step, yy += rows) {
    const scrntype_t *src = src_buf + y * sw;
    for (int x = 1; x <= sw; x++) {
      scrntype_t c = src[x - 1];
      t0[x] = A_OF_COLOR(c);
      r0[x] = R_OF_COLOR(c);
      g0[x] = G_OF_COLOR(c);
      b0[x] = B_OF_COLOR(c);
      r1[x] = r0[x] >> 3;
      g1[x] = g0[x] >> 3;
      b1[x] = b0[x] >> 3;
    }
    scrntype_t *bright = dst_buf + yy * dw;
    scrntype_t *dim = dst_buf + (yy + rows - 1) * dw;
    for (int x = 1, xx = 0; x <= sw; x++, xx += px) {
      const uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
      const uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
      const uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
      const uint32_t br = RGBF_BRIGHT(r), bg = RGBF_BRIGHT(g), bb = RGBF_BRIGHT(b);
      const uint32_t dr = RGBF_DIM(r), dg = RGBF_DIM(g), db = RGBF_DIM(b);
      if (px == 3) {
        bright[xx + 0] = RGB_COLOR(32 + br, 0, 0);
        bright[xx + 1] = RGB_COLOR(0, 32 + bg, 0);
        bright[xx + 2] = RGB_COLOR(0, 0, 32 + bb);
      } else if (px == 2) {
        bright[xx + 0] = RGB_COLOR(32 + br, 32 + bg, 32 + bb);
        bright[xx + 1] = RGB_COLOR(16 + dr, 16 + dg, 16 + db);
      } else {
        bright[xx + 0] = RGB_COLOR(32 + br, 32 + bg, 32 + bb);
      }
      if (dim_rows == 0) continue;
      if (t0[x]) {
        for (int i = 0; i < px; i++) dim[xx + i] = bright[xx + i];
      } else if (px == 3) {
        dim[xx + 0] = RGB_COLOR(32 + dr, 0, 0);
        dim[xx + 1] = RGB_COLOR(0, 32 + dg, 0);
        dim[xx + 2] = RGB_COLOR(0, 0, 32 + db);
      } else if (px == 2) {
        dim[xx + 0] = RGB_COLOR(32 + dr, 32 + dg, 32 + db);
        dim[xx + 1] = RGB_COLOR(16 + dr, 16 + dg, 16 + db);
      } else {
        dim[xx + 0] = RGB_COLOR(32 + dr, 32 + dg, 32 + db);
      }
    }
    for (int i = 1; i < rows - dim_rows; i++) {
      memcpy(bright + i * dw, bright, dw * sizeof(scrntype_t));
    }
    if (dim_rows == 2) {
      memcpy(dim - dw, dim, dw * sizeof(scrntype_t));
    }
  }
}

// Picks the texture the VM screen is drawn from this frame (the RGB-filtered
// one when that filter is on) and sets its SDL scale mode.
// pixel_w/h are the on-screen size in physical pixels. As in the original,
// the filter runs at ceil(on-screen / VM size), here capped at x3; the GPU
// scales the rest of the way. That remaining step uses nearest when it is an
// exact integer ratio (stripes stay crisp) and linear otherwise, since
// nearest would drop or double stripe columns unevenly.
SDL_Texture *OSD::prepare_vm_screen_texture(float pixel_w, float pixel_h) {
  SDL_Texture *tex = screen_texture;
  if (config.filter_type == SCREEN_FILTER_RGB && vm_screen_buffer &&
      vm_screen_width > 0 && vm_screen_height > 0 &&
      vm_screen_width <= RGB_FILTER_MAX_WIDTH) {
    // Small tolerance so an exact x2.0 doesn't round up to x3 on float noise.
    int px = (int)SDL_ceilf(pixel_w / (float)vm_screen_width - 0.01f);
    int py = (int)SDL_ceilf(pixel_h / (float)vm_screen_height - 0.01f);
    px = SDL_clamp(px, 1, 3);
    py = SDL_clamp(py, 1, 3);
    const int fw = vm_screen_width * px;
    const int fh = vm_screen_height * py;
    if (!filter_texture || filter_width != fw || filter_height != fh) {
      if (filter_texture) SDL_DestroyTexture(filter_texture);
      filter_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, fw, fh);
      filter_width = fw;
      filter_height = fh;
      filter_buffer.assign((size_t)fw * fh, 0);
    }
    if (filter_texture) {
      apply_rgb_filter(vm_screen_buffer, vm_screen_width, vm_screen_height,
                       screen_skip_line, px, py, filter_buffer.data());
      SDL_UpdateTexture(filter_texture, NULL, filter_buffer.data(),
                        fw * (int)sizeof(scrntype_t));
      tex = filter_texture;
      const float rx = pixel_w / (float)fw, ry = pixel_h / (float)fh;
      const bool integer_ratio =
          SDL_fabsf(rx - SDL_roundf(rx)) < 0.01f && SDL_roundf(rx) >= 1.0f &&
          SDL_fabsf(ry - SDL_roundf(ry)) < 0.01f && SDL_roundf(ry) >= 1.0f;
      SDL_SetTextureScaleMode(tex, integer_ratio ? SDL_SCALEMODE_NEAREST
                                                 : SDL_SCALEMODE_LINEAR);
      return tex;
    }
  }
  SDL_ScaleMode mode = SDL_SCALEMODE_LINEAR;
  if (config.screen_scale_mode == 0) mode = SDL_SCALEMODE_NEAREST;
  else if (config.screen_scale_mode == 2) mode = SDL_SCALEMODE_PIXELART;
  SDL_SetTextureScaleMode(tex, mode);
  return tex;
}

int OSD::draw_screen() {
  // SDL_Renderer and the ImGui context are single-threaded. The debugger
  // thread (EMU::open_debugger) calls EMU::draw_screen() every REPL
  // iteration to mirror the original console-based debugger's behavior, but
  // the main loop (src/sdl3/main.cpp) already redraws every frame on its
  // own regardless of debugger state, so it's safe -- and required for
  // thread-safety -- to no-op here when called off the main thread.
  if (std::this_thread::get_id() != main_thread_id)
    return 0;

  // Create/destroy the debugger console's own SDL_Window as requested by
  // the debugger thread (open_console()/close_console() only flag the
  // request; actually touching SDL/ImGui must happen here, on the main
  // thread).
  process_debugger_window_requests();

  if (!renderer || !screen_texture || !vm_screen_buffer)
    return 0;

  // vm->draw_screen() の直後の画面を録画する
  record_video_frame();
  update_recording_state();

  uint64_t current_tick = SDL_GetTicks();

  // Update FPS calculation

    frame_count++;
    if (current_tick - last_fps_tick >= 1000) {
      current_fps = (float)frame_count * 1000.0f / (float)(current_tick - last_fps_tick);
      last_fps_tick = current_tick;
      frame_count = 0;
    }




  void *pixels;

  int pitch;

  if (SDL_LockTexture(screen_texture, NULL, &pixels, &pitch)) {

    for (int y = 0; y < vm_screen_height; y++) {

      memcpy((uint8_t *)pixels + y * pitch,

             vm_screen_buffer + y * vm_screen_width,

             vm_screen_width * sizeof(scrntype_t));

    }

    SDL_UnlockTexture(screen_texture);

  }



  // Speed control via VSync. Apply only when mode changes.
  const int desired_vsync_mode = (emu ? emu->is_fast_forward() : config.full_speed) ? 0 : 1;
  if (applied_vsync_mode != desired_vsync_mode) {
    SDL_SetRenderVSync(renderer, desired_vsync_mode);
    applied_vsync_mode = desired_vsync_mode;
  }



  // Background clear

  SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);

  SDL_RenderClear(renderer);



    if (!imgui_initialized) {
      static int warn_count = 0;
      if (warn_count < 5) {
        OSD_LOG("draw_screen called but imgui not initialized! (warn #%d)", warn_count);
        warn_count++;
      }
      SDL_RenderPresent(renderer);
      return 0;
    }

    if (language_change_pending) {
      current_lang = pending_lang;
      language_change_pending = false;
      load_font();
    }

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

      bool is_fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);

    ImGuiIO &io = ImGui::GetIO();
    float fb_scale_x = io.DisplayFramebufferScale.x;
    float fb_scale_y = io.DisplayFramebufferScale.y;
    if (fb_scale_x <= 0.0f) fb_scale_x = 1.0f;
    if (fb_scale_y <= 0.0f) fb_scale_y = 1.0f;
    SDL_SetRenderScale(renderer, fb_scale_x, fb_scale_y);

    // Menus and keyboard focus must not override the inactivity timeout. An
    // open menu is itself an ImGui popup, so treating every popup as a reason
    // to stay visible leaves the fullscreen UI on indefinitely.
    bool ui_visible = !is_fullscreen ||
                      (current_tick - last_ui_interaction_tick < 5000) ||
                      show_state_dialog || show_about_dialog || native_dialog_open;

      if (ui_visible) {
        SDL_ShowCursor();
      } else {
        if (is_fullscreen) SDL_HideCursor();
      }
        float menu_height = 0;
    bool menu_tree_open = false;
    if (show_menu && ui_visible && ImGui::BeginMainMenuBar()) {
      menu_tree_open = draw_menu_contents();
      menu_height = ImGui::GetFrameHeight();
      ImGui::EndMainMenuBar();
    }

    // Process pending memory dump from folder dialog callback
    if (pending_memdump && !pending_memdump_dir.empty()) {
      std::time_t t = std::time(nullptr);
      std::tm tm_local;
#if defined(_WIN32)
      localtime_s(&tm_local, &t);
#else
      localtime_r(&t, &tm_local);
#endif
      char stamp[32];
      std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm_local);
      std::string dir = pending_memdump_dir + "/BubiC_memdump_" + stamp;
      bool ok = vm ? vm->dump_memory(dir.c_str()) : false;
      fprintf(stderr, "%s %s\n",
              ok ? "Memory dump written to"
                 : "Memory dump FAILED at",
              dir.c_str());
      pending_memdump = false;
      pending_memdump_dir.clear();
    }

    // Draw Status Bar at the bottom
    const float status_height = 24.0f;
    if (ui_visible) {
      draw_status_bar();
    }

    if (show_state_dialog) {
      draw_state_dialog();
    }

    if (show_about_dialog) {
      draw_about_dialog();
    }

    // VM Screen Scaling
    static const float scales[] = { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f };
    int idx = config.window_scale_idx;
    if (idx < 0 || idx > 4) idx = 2;
    float scale = scales[idx];

      int current_w, current_h;
      SDL_GetWindowSize(window, &current_w, &current_h);
        if (is_fullscreen) {
      // フルスクリーン時は画面全体を使って最大拡大（UIは重畳するため高さを引かない）
      float max_scale_w = (float)current_w / 640.0f;
      float max_scale_h = (float)current_h / 400.0f;
      scale = (max_scale_w < max_scale_h) ? max_scale_w : max_scale_h;
    } else {
      // ウィンドウ時はUIの高さを確保してリサイズ
      int target_h_window = (int)(400.0f * scale + menu_height + status_height);
      int target_w_window = (int)(640.0f * scale);
      if (requested_window_w != target_w_window ||
          requested_window_h != target_h_window) {
        SDL_SetWindowSize(window, target_w_window, target_h_window);
        requested_window_w = target_w_window;
        requested_window_h = target_h_window;
        window_width = target_w_window;
        window_height = target_h_window;
      }

      // Follow actual client size (points) so Host->Screen resize is reflected reliably on HiDPI.
      SDL_GetWindowSize(window, &current_w, &current_h);
      float content_h = (float)current_h - menu_height - status_height;
      if (content_h < 1.0f) content_h = 1.0f;
      float max_scale_w = (float)current_w / 640.0f;
      float max_scale_h = content_h / 400.0f;
      scale = (max_scale_w < max_scale_h) ? max_scale_w : max_scale_h;
      if (scale < 0.1f) scale = 0.1f;
    }

    // VMの画面を描画（フルスクリーン時は画面中央に配置）
    float draw_w = 640.0f * scale;
    float draw_h = 400.0f * scale;
    float draw_x = ((float)current_w - draw_w) / 2.0f;
    float draw_y;
    if (is_fullscreen) {
      draw_y = ((float)current_h - draw_h) / 2.0f;
    } else {
      float content_h = (float)current_h - menu_height - status_height;
      if (content_h < draw_h) {
        draw_y = menu_height;
      } else {
        draw_y = menu_height + (content_h - draw_h) / 2.0f;
      }
    }

    SDL_FRect dest_rect = { draw_x, draw_y, draw_w, draw_h };
    vm_screen_rect = dest_rect;
    vm_screen_rect_valid = true;
    SDL_RenderTexture(renderer,
                      prepare_vm_screen_texture(draw_w * fb_scale_x, draw_h * fb_scale_y),
                      NULL, &dest_rect);

    // Closing a native file dialog does not hand key focus back to the main
    // window on macOS, so keys don't reach the VM until it is clicked.
    if (prev_native_dialog_open && !native_dialog_open) {
      SDL_RaiseWindow(window);
    }
    prev_native_dialog_open = native_dialog_open;

    process_pending_insert();
    process_pending_dd();
    process_pending_save();
    process_pending_tape();
    process_pending_cd();
    process_pending_screenshot();
    process_pending_record();

    // Pause emulation only when settings UI is actually open.
    // Hovering the menu bar should not pause the VM.
    uint32_t next_reason = UI_REASON_NONE;
    if (menu_tree_open) {
      next_reason |= UI_REASON_MENU_TREE;
    }
    if (native_dialog_open) {
      next_reason |= UI_REASON_NATIVE_DIALOG;
    }
    if (show_state_dialog) {
      next_reason |= UI_REASON_MENU_TREE;
    }
    if (show_about_dialog) {
      next_reason |= UI_REASON_MENU_TREE;
    }
    // The debugger console intentionally never contributes to next_reason/
    // ui_interacting: unlike other dialogs, it must not pause VM execution,
    // or the CPU being debugged would never reach a breakpoint. It also
    // lives in its own SDL_Window now, so its keystrokes never reach this
    // window's event handling in the first place (see update_input()).
    const bool next_ui_interacting = (next_reason != UI_REASON_NONE);
    if (!prev_ui_interacting && next_ui_interacting) {
      clear_all_pressed_keys();
    }
    if (prev_ui_interacting != next_ui_interacting) {
      set_audio_pause_for_ui(next_ui_interacting);
    }
    ui_interacting = next_ui_interacting;
    ui_interacting_reason = next_reason;
    prev_ui_interacting = next_ui_interacting;




  ImGui::Render();

  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);



  SDL_RenderPresent(renderer);

  if (debugger_window) {
    draw_debugger_window();
  }

  return 0;

}





// Methods
void OSD::power_off() { terminated = true; }
void OSD::suspend() {}
void OSD::restore() {}

void OSD::lock_vm() {
  if (vm_mutex) {
    SDL_LockMutex(vm_mutex);
  }
  lock_count++;
}

void OSD::unlock_vm() {
  lock_count--;
  if (vm_mutex) {
    SDL_UnlockMutex(vm_mutex);
  }
}

void OSD::draw_status_bar() {
  ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float status_height = 24.0f;
  ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - status_height));
  ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, status_height));

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                           ImGuiWindowFlags_NoBringToFrontOnFocus;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 2));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));

  if (ImGui::Begin("StatusBar", NULL, flags)) {
    // Disk Access Lamps
    uint32_t accessed = 0;
    if (vm) {
      accessed = ((VM*)vm)->is_floppy_disk_accessed();
    }

    auto draw_lamp = [](const char *label, ImU32 fill) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(label);
      ImVec2 text_min = ImGui::GetItemRectMin();
      ImVec2 text_max = ImGui::GetItemRectMax();
      float text_center_y = (text_min.y + text_max.y) * 0.5f + 1;
      ImGui::SameLine(0.0f, 4.0f);

      const float lamp_size = 10.0f;
      ImVec2 cursor = ImGui::GetCursorScreenPos();
      // ImGui 1.93+ anti-aliases rect edges at non-integer coordinates,
      // so snap to whole pixels to keep the lamp crisp.
      float lamp_y = floorf(text_center_y - (lamp_size * 0.5f));
      ImVec2 lamp_min(floorf(cursor.x), lamp_y);
      ImVec2 lamp_max(cursor.x + lamp_size, lamp_y + lamp_size);

      ImDrawList *dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(lamp_min, lamp_max, fill, 2.0f);
      dl->AddRect(lamp_min, lamp_max, IM_COL32(200, 200, 200, 96), 2.0f);

      // Reserve layout width/height in the same line after custom draw.
      ImGui::Dummy(ImVec2(lamp_size, text_max.y - text_min.y));
    };

    // "FD 2:■ 1:■" のように FD は一度だけ書く
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("FD");
    for (int i = 1; i >= 0; i--) {
      ImGui::SameLine(0.0f, i == 1 ? 6.0f : 8.0f);
      bool active = (accessed & (1 << i));
      char label[8];
      snprintf(label, sizeof(label), "%d:", i + 1);
      draw_lamp(label, active ? IM_COL32(255, 32, 32, 255) : IM_COL32(64, 16, 16, 255));
    }

    // CMT lamp: dim while a tape is inserted, bright while playing with motor on.
    {
      ImU32 fill = IM_COL32(64, 16, 16, 255);
      if (vm && vm->is_frame_skippable()) {
        fill = IM_COL32(255, 32, 32, 255);
      } else if (vm && vm->is_tape_inserted(0)) {
        fill = IM_COL32(128, 24, 24, 255);
      }
      ImGui::SameLine(0.0f, 10.0f);
      draw_lamp("CMT:", fill);
    }

#ifdef USE_COMPACT_DISC
    // CD lamp: lit only while being accessed, like the FD lamps.
    if (vm && vm->is_compact_disc_connected(0)) {
      ImU32 fill = vm->is_compact_disc_accessed() ? IM_COL32(255, 32, 32, 255)
                                                   : IM_COL32(64, 16, 16, 255);
      ImGui::SameLine(0.0f, 10.0f);
      draw_lamp("CD:", fill);
    }
#endif

    // Volume slider (right of CMT).
    // ラベルの文字の代わりにスピーカーを描く（フォントに頼らない）。
    // 音量に応じて音の波を 0〜2 本、0% なら × を出す
    ImGui::SameLine(0.0f, 16.0f);
    {
      const float icon_w = 18.0f;
      const float h = ImGui::GetFrameHeight();
      const ImVec2 pos = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(icon_w, h));
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", (const char *)Lang::Volume);
      }
      ImDrawList *dl = ImGui::GetWindowDrawList();
      const ImU32 col = IM_COL32(220, 220, 220, 255);
      const float cy = floorf(pos.y + h * 0.5f) + 0.5f;
      const float x0 = floorf(pos.x) + 0.5f;
      // 本体（四角）とコーン（台形）
      dl->AddRectFilled(ImVec2(x0, cy - 2.5f), ImVec2(x0 + 3.0f, cy + 2.5f), col);
      const ImVec2 cone[4] = {ImVec2(x0 + 3.0f, cy - 2.5f), ImVec2(x0 + 7.0f, cy - 6.0f),
                              ImVec2(x0 + 7.0f, cy + 6.0f), ImVec2(x0 + 3.0f, cy + 2.5f)};
      dl->AddConvexPolyFilled(cone, 4, col);
      const float wx = x0 + 8.0f;
      if (config.master_volume <= 0) {
        dl->AddLine(ImVec2(wx + 2.0f, cy - 3.0f), ImVec2(wx + 8.0f, cy + 3.0f), col, 1.5f);
        dl->AddLine(ImVec2(wx + 2.0f, cy + 3.0f), ImVec2(wx + 8.0f, cy - 3.0f), col, 1.5f);
      } else {
        const float a = 0.9f; // 波の開き（ラジアン）
        dl->PathArcTo(ImVec2(wx - 1.0f, cy), 3.5f, -a, a, 8);
        dl->PathStroke(col, ImDrawFlags_None, 1.5f);
        if (config.master_volume > 50) {
          dl->PathArcTo(ImVec2(wx - 1.0f, cy), 7.0f, -a, a, 10);
          dl->PathStroke(col, ImDrawFlags_None, 1.5f);
        }
      }
    }
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::PushItemWidth(100.0f);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    int vol = config.master_volume;
    if (ImGui::SliderInt("##master_volume", &vol, 0, 100, "%d%%")) {
      if (vol < 0) vol = 0;
      if (vol > 100) vol = 100;
      config.master_volume = vol;
      if (audio_stream) {
        (void)SDL_SetAudioStreamGain(audio_stream, config.master_volume / 100.0f);
      }
    }
    ImGui::PopItemFlag();
    ImGui::PopItemWidth();

    uint64_t now_tick = SDL_GetTicks();

    // Right-aligned metrics (avoid overlap regardless of text length).
    // Decay emu FPS when no VM frames are being advanced.
    if (last_emu_progress_tick != 0 &&
        (now_tick - last_emu_progress_tick) > 1000 &&
        emu_frames_accum == 0) {
      emu_fps = 0.0f;
    }

    char fps_text[128];
    char view_text[64], core_text[64];
    snprintf(view_text, sizeof(view_text), (const char*)Lang::FPSView, current_fps);
    snprintf(core_text, sizeof(core_text), (const char*)Lang::FPSCore, emu_fps);
    snprintf(fps_text, sizeof(fps_text), "%s  %s", view_text, core_text);

    char clock_text[64] = "";
    const char *boot_str = "";
#if defined(PC8001_VARIANT)
    if (config.boot_mode == 0) boot_str = "V1";
    else if (config.boot_mode == 1) boot_str = "V2";
    else if (config.boot_mode == 2) boot_str = "N";
#else
    if (config.boot_mode == 0) boot_str = "V1S";
    else if (config.boot_mode == 1) boot_str = "V1H";
    else if (config.boot_mode == 2) boot_str = "V2";
    else if (config.boot_mode == 3) boot_str = "N";
    else if (config.boot_mode == 4) boot_str = "V2CD";
#endif

    // MHz は合字の ㎒ (U+3392) で詰める。フォントに無ければ "MHz" のまま
    static int mhz_glyph = -1; // -1: 未確認, 0: 無い, 1: ある
    if (mhz_glyph < 0) {
      mhz_glyph = ImGui::GetFontBaked()->FindGlyphNoFallback((ImWchar)0x3392) ? 1 : 0;
    }
    const char *mhz = mhz_glyph ? "\xE3\x8E\x92" : "MHz";
    int cpu_mhz = 4;
#ifdef SUPPORT_PC88_HIGH_CLOCK
    if (config.cpu_type == 0 || config.cpu_type == 2) {
      cpu_mhz = 8;
    }
#endif
    char cpu_str[16];
    snprintf(cpu_str, sizeof(cpu_str), "%d%s", cpu_mhz, mhz);
    char speed_suffix[32] = "";
    if (config.cpu_power != 1.0f) {
      if (config.cpu_power < 1.0f)
        snprintf(speed_suffix, sizeof(speed_suffix), " x%.2g", config.cpu_power);
      else
        snprintf(speed_suffix, sizeof(speed_suffix), " x%d", (int)config.cpu_power);
    }
    if (config.full_speed) {
      strncat(speed_suffix, "+", sizeof(speed_suffix) - strlen(speed_suffix) - 1);
    }
    snprintf(clock_text, sizeof(clock_text), "%s %s%s", boot_str, cpu_str, speed_suffix);

    float right = ImGui::GetWindowWidth() - 12.0f;

    float fps_w = ImGui::CalcTextSize(fps_text).x;
    ImGui::SameLine(right - fps_w);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", fps_text);
    right -= (fps_w + 16.0f);

    if (clock_text[0] != '\0') {
      float clock_w = ImGui::CalcTextSize(clock_text).x;
      ImGui::SameLine(right - clock_w);
      ImGui::AlignTextToFramePadding();
      if (config.full_speed) {
        ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "%s", clock_text);
      } else {
        ImGui::Text("%s", clock_text);
      }
      right -= (clock_w + 16.0f);
    }

    // 録画・録音・変換中の表示（赤丸はフォントに頼らず描く）。
    // REC / WAV はクリックでその場で停止できる
    {
      struct RecBadge {
        const char *id;
        std::string text;
        bool converting;
        const char *tooltip;
      };
      std::vector<RecBadge> badges;
      if (now_record_video)
        badges.push_back({"##rec_video", "REC", false, (const char *)Lang::StopRecordVideo});
      if (now_record_sound)
        badges.push_back({"##rec_sound", "WAV", false, (const char *)Lang::StopRecordSound});
      if (video_rec.is_finalizing())
        badges.push_back({"##rec_conv", (const char *)Lang::ConvertingVideo, true, NULL});

      const float dot_r = 5.0f;
      const float dot_gap = 6.0f;
      const float badge_gap = 10.0f;
      const float h = ImGui::GetFrameHeight();
      float total_w = 0.0f;
      for (size_t i = 0; i < badges.size(); i++) {
        total_w += dot_r * 2.0f + dot_gap + ImGui::CalcTextSize(badges[i].text.c_str()).x;
        if (i > 0) total_w += badge_gap;
      }
      if (!badges.empty()) {
        const bool blink_on = ((SDL_GetTicks() / 500) % 2) == 0;
        for (size_t i = 0; i < badges.size(); i++) {
          const RecBadge &b = badges[i];
          const float text_w = ImGui::CalcTextSize(b.text.c_str()).x;
          const ImVec2 size(dot_r * 2.0f + dot_gap + text_w, h);
          if (i == 0) {
            ImGui::SameLine(right - total_w);
          } else {
            ImGui::SameLine(0.0f, badge_gap);
          }
          const ImVec2 pos = ImGui::GetCursorScreenPos();
          bool clicked = false;
          bool hovered = false;
          if (b.converting) {
            ImGui::Dummy(size);
          } else {
            clicked = ImGui::InvisibleButton(b.id, size);
            hovered = ImGui::IsItemHovered();
            if (hovered) {
              ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
              ImGui::SetTooltip("%s", b.tooltip);
            }
          }
          ImDrawList *dl = ImGui::GetWindowDrawList();
          if (hovered) {
            dl->AddRectFilled(ImVec2(pos.x - 4.0f, pos.y), ImVec2(pos.x + size.x + 4.0f, pos.y + h),
                              IM_COL32(255, 255, 255, 40), 3.0f);
          }
          const ImU32 col = b.converting ? IM_COL32(255, 160, 0, 255) : IM_COL32(255, 70, 70, 255);
          if (b.converting || blink_on || hovered) {
            dl->AddCircleFilled(ImVec2(pos.x + dot_r, pos.y + h * 0.5f), dot_r, col);
          }
          dl->AddText(ImVec2(pos.x + dot_r * 2.0f + dot_gap,
                             pos.y + (h - ImGui::GetTextLineHeight()) * 0.5f),
                      col, b.text.c_str());
          if (clicked) {
            if (strcmp(b.id, "##rec_video") == 0) {
              stop_record_video();
            } else {
              stop_record_sound();
            }
          }
        }
        right -= (total_w + 16.0f);
      }
    }

    if (mouse_enabled && mouse_icon_texture) {
      const float icon_w = 11.0f;
      const float icon_h = 16.0f;
      const float icon_x = right - icon_w;
      const float icon_y = ImGui::GetWindowPos().y +
                           (ImGui::GetWindowHeight() - icon_h) * 0.5f - 2.0f;
      ImGui::GetWindowDrawList()->AddImage(
          (ImTextureID)(uintptr_t)mouse_icon_texture,
          ImVec2(icon_x, icon_y),
          ImVec2(icon_x + icon_w, icon_y + icon_h));
    }

    ImGui::End();
  }
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
}

std::string OSD::thumbnail_path_for_state(const _TCHAR *state_path) {
  std::string s(tchar_to_char(state_path));
  s += ".bmp";
  return s;
}

void OSD::release_state_thumbnails() {
  for (int i = 0; i < 10; i++) {
    if (state_thumb_tex[i]) {
      SDL_DestroyTexture(state_thumb_tex[i]);
      state_thumb_tex[i] = NULL;
    }
    state_thumb_w[i] = 0;
    state_thumb_h[i] = 0;
  }
}

void OSD::refresh_state_thumbnails() {
  release_state_thumbnails();
  if (!emu || !renderer) return;
  for (int i = 0; i < 10; i++) {
    _TCHAR state_path_copy[_MAX_PATH];
    my_tcscpy_s(state_path_copy, _MAX_PATH, emu->state_file_path(i));
    std::string thumb = thumbnail_path_for_state(state_path_copy);
    SDL_Surface *surf = SDL_LoadBMP(thumb.c_str());
    if (!surf) continue;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
      SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
      state_thumb_tex[i] = tex;
      state_thumb_w[i] = surf->w;
      state_thumb_h[i] = surf->h;
    }
    SDL_DestroySurface(surf);
  }
}

namespace {
struct ScaleTap {
  int index;
  float weight;
};

// For each destination pixel, lists the source pixels it covers and the
// share of its area each one takes (an area-average, or box, filter).
std::vector<std::vector<ScaleTap>> build_area_taps(int src_len, int dst_len) {
  std::vector<std::vector<ScaleTap>> taps(dst_len);
  const double scale = (double)src_len / dst_len;
  for (int d = 0; d < dst_len; d++) {
    const double s0 = d * scale;
    const double s1 = (d + 1) * scale;
    const int last = (std::min)(src_len, (int)std::ceil(s1));
    for (int i = (int)std::floor(s0); i < last; i++) {
      const double overlap = (std::min)(s1, (double)(i + 1)) - (std::max)(s0, (double)i);
      if (overlap > 0.0) {
        taps[d].push_back({i, (float)(overlap / scale)});
      }
    }
  }
  return taps;
}
} // namespace

void OSD::save_state_thumbnail_for_slot(int slot) {
  if (!emu || !vm_screen_buffer || vm_screen_width <= 0 || vm_screen_height <= 0) return;
  _TCHAR state_path_copy[_MAX_PATH];
  my_tcscpy_s(state_path_copy, _MAX_PATH, emu->state_file_path(slot));
  std::string thumb = thumbnail_path_for_state(state_path_copy);

  // 200-line modes draw each line twice, and the odd copy holds the
  // scanline. Sampling only the even lines keeps scanlines out of the
  // thumbnail. 400-line mode uses every line, so it is left as is.
  const bool even_lines_only = screen_skip_line && vm_screen_height >= 2;
  const int src_w = vm_screen_width;
  const int src_h = even_lines_only ? vm_screen_height / 2 : vm_screen_height;
  const int src_stride = even_lines_only ? vm_screen_width * 2 : vm_screen_width;

  // Half of the 640x400 screen, so a PC-88 frame shrinks by exactly 2:1.
  // Bilinear scaling to a non-integer ratio skips source pixels and turns
  // dithered patterns into vertical stripes, so average whole areas instead.
  const int tw = 320;
  const int th = 200;
  SDL_Surface *dst = SDL_CreateSurface(tw, th, SDL_PIXELFORMAT_XRGB8888);
  if (!dst) return;

  const auto x_taps = build_area_taps(src_w, tw);
  const auto y_taps = build_area_taps(src_h, th);
  for (int dy = 0; dy < th; dy++) {
    Uint32 *out = (Uint32 *)((Uint8 *)dst->pixels + dy * dst->pitch);
    for (int dx = 0; dx < tw; dx++) {
      float r = 0.0f, g = 0.0f, b = 0.0f;
      for (const ScaleTap &ty : y_taps[dy]) {
        const scrntype_t *row = vm_screen_buffer + ty.index * src_stride;
        for (const ScaleTap &tx : x_taps[dx]) {
          const Uint32 c = (Uint32)row[tx.index];
          const float w = ty.weight * tx.weight;
          r += w * (float)((c >> 16) & 0xff);
          g += w * (float)((c >> 8) & 0xff);
          b += w * (float)(c & 0xff);
        }
      }
      const Uint32 ri = (Uint32)(std::min)(255.0f, r + 0.5f);
      const Uint32 gi = (Uint32)(std::min)(255.0f, g + 0.5f);
      const Uint32 bi = (Uint32)(std::min)(255.0f, b + 0.5f);
      out[dx] = (ri << 16) | (gi << 8) | bi;
    }
  }
  SDL_SaveBMP(dst, thumb.c_str());
  SDL_DestroySurface(dst);
}

void OSD::open_state_dialog() {
  show_state_dialog = true;
  state_dialog_selected = 0;
  refresh_state_thumbnails();
}

void OSD::close_state_dialog() {
  show_state_dialog = false;
  release_state_thumbnails();
}

void OSD::draw_state_dialog() {
  ImGuiViewport *viewport = ImGui::GetMainViewport();
  const float dlg_w = 480.0f;
  const float dlg_h = 360.0f;
  ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f,
                                 viewport->Pos.y + viewport->Size.y * 0.5f),
                          ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(dlg_w, dlg_h), ImGuiCond_Appearing);

  bool open = true;
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
  ImGui::SetNextWindowSizeConstraints(ImVec2(dlg_w, dlg_h), ImVec2(FLT_MAX, FLT_MAX));
  if (!ImGui::Begin((const char *)Lang::StateDialogTitle, &open, flags)) {
    ImGui::End();
    if (!open) close_state_dialog();
    return;
  }

  const float btn_panel_w = 100.0f;
  const float thumb_w = 256.0f;
  const float thumb_h = 160.0f;
  const float row_h = thumb_h + 6.0f;

  // Compute dimensions for inner regions
  ImVec2 avail = ImGui::GetContentRegionAvail();
  float reserve_bottom = ImGui::GetFrameHeightWithSpacing();
  float list_w = avail.x - btn_panel_w - 12.0f;
  float list_h = avail.y - reserve_bottom;

  // Collect slot info
  bool slot_exists[10];
  char slot_time[10][40];
  _TCHAR slot_path[10][_MAX_PATH];
  for (int i = 0; i < 10; i++) {
    my_tcscpy_s(slot_path[i], _MAX_PATH, emu->state_file_path(i));
    slot_exists[i] = fs::exists(tchar_to_char(slot_path[i]));
    slot_time[i][0] = '\0';
    if (slot_exists[i]) {
      auto ftime = fs::last_write_time(tchar_to_char(slot_path[i]));
      auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
          ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
      std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
      std::tm *local_t = std::localtime(&tt);
      if (local_t) std::strftime(slot_time[i], sizeof(slot_time[i]),
                                 "%Y/%m/%d %H:%M:%S", local_t);
    }
  }

  // Left: scrollable slot list
  ImGui::BeginChild("##state_list", ImVec2(list_w, list_h), true);
  for (int i = 0; i < 10; i++) {
    ImGui::PushID(i);
    bool selected = (state_dialog_selected == i);

    ImVec2 row_pos = ImGui::GetCursorScreenPos();
    if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_AllowOverlap,
                          ImVec2(0, row_h))) {
      state_dialog_selected = i;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      state_dialog_selected = i;
      if (slot_exists[i]) {
        emu->load_state(slot_path[i]);
        ImGui::PopID();
        ImGui::EndChild();
        ImGui::End();
        close_state_dialog();
        return;
      }
    }

    ImDrawList *dl = ImGui::GetWindowDrawList();
    // ImGui 1.93+ anti-aliases rect edges at non-integer coordinates,
    // so keep all overlay rects on whole pixels.
    float thumb_x = floorf(row_pos.x + 4.0f);
    float thumb_y = floorf(row_pos.y + 3.0f);
    ImVec2 tmin(thumb_x, thumb_y);
    ImVec2 tmax(thumb_x + thumb_w, thumb_y + thumb_h);
    if (state_thumb_tex[i]) {
      dl->AddImage((ImTextureID)(uintptr_t)state_thumb_tex[i], tmin, tmax);
    } else {
      dl->AddRectFilled(tmin, tmax, IM_COL32(40, 40, 40, 255));
    }
    dl->AddRect(tmin, tmax, IM_COL32(160, 160, 160, 255));

    // Slot number overlay (top-left)
    char slot_label[32];
    snprintf(slot_label, sizeof(slot_label), (const char *)Lang::Slot, i);
    ImVec2 ls = ImGui::CalcTextSize(slot_label);
    dl->AddRectFilled(
        ImVec2(tmin.x, tmin.y),
        ImVec2(tmin.x + ceilf(ls.x) + 12.0f, tmin.y + ceilf(ls.y) + 6.0f),
        IM_COL32(0, 0, 0, 180));
    dl->AddText(ImVec2(tmin.x + 6.0f, tmin.y + 3.0f),
                IM_COL32(255, 255, 255, 255), slot_label);

    // Datetime overlay (bottom strip)
    const char *time_text = slot_exists[i] ? slot_time[i] : (const char *)Lang::NoData;
    ImVec2 ts = ImGui::CalcTextSize(time_text);
    float strip_h = ceilf(ts.y) + 6.0f;
    dl->AddRectFilled(
        ImVec2(tmin.x, tmax.y - strip_h),
        ImVec2(tmax.x, tmax.y),
        IM_COL32(0, 0, 0, 180));
    dl->AddText(
        ImVec2(tmax.x - ts.x - 6.0f, tmax.y - strip_h + 3.0f),
        IM_COL32(255, 255, 255, 255), time_text);

    ImGui::PopID();
  }
  ImGui::EndChild();

  // Right: action buttons
  ImGui::SameLine();
  ImGui::BeginChild("##state_actions", ImVec2(btn_panel_w, list_h), false);
  int sel = state_dialog_selected;
  bool sel_exists = (sel >= 0 && sel < 10) ? slot_exists[sel] : false;

  auto save_selected = [&]() {
    emu->save_state(slot_path[sel]);
    save_state_thumbnail_for_slot(sel);
    refresh_state_thumbnails();
  };
  // Popups are opened after EndChild() so they share the dialog's ID scope.
  bool ask_overwrite = false;
  bool ask_delete = false;

  if (ImGui::Button((const char *)Lang::SaveBtn, ImVec2(-FLT_MIN, 0))) {
    if (sel_exists) {
      ask_overwrite = true;
    } else {
      save_selected();
    }
  }
  // Keep Save and Load a full button apart to avoid misclicks.
  ImGui::Dummy(ImVec2(0, ImGui::GetFrameHeight()));
  ImGui::BeginDisabled(!sel_exists);
  if (ImGui::Button((const char *)Lang::LoadBtn, ImVec2(-FLT_MIN, 0))) {
    emu->load_state(slot_path[sel]);
    ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::End();
    close_state_dialog();
    return;
  }
  ImGui::EndDisabled();
  // Delete sits at the bottom of the panel, away from Save and Load.
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                       ImGui::GetContentRegionAvail().y -
                       ImGui::GetFrameHeight());
  ImGui::BeginDisabled(!sel_exists);
  if (ImGui::Button((const char *)Lang::DeleteBtn, ImVec2(-FLT_MIN, 0))) {
    ask_delete = true;
  }
  ImGui::EndDisabled();
  ImGui::EndChild();

  // Returns true on the frame the user confirms. The popup is modal, so the
  // selected slot cannot change while it is open.
  auto confirm_popup = [&](const char *id, bool request, const char *title,
                           const char *message, const char *action) {
    std::string name = std::string(title) + id;
    if (request) ImGui::OpenPopup(name.c_str());
    ImVec2 pos = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImGui::SetNextWindowPos(ImVec2(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool confirmed = false;
    if (ImGui::BeginPopupModal(name.c_str(), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings)) {
      ImGui::Text(message, sel);
      ImGui::Spacing();
      if (ImGui::Button(action, ImVec2(120, 0))) {
        confirmed = true;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine(0.0f, 24.0f);
      if (ImGui::Button((const char *)Lang::CancelBtn, ImVec2(120, 0)) ||
          ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::CloseCurrentPopup();
      }
      ImGui::SetItemDefaultFocus();
      ImGui::EndPopup();
    }
    return confirmed;
  };
  if (confirm_popup("###overwrite_state", ask_overwrite, Lang::SaveBtn,
                    Lang::ConfirmOverwriteState, Lang::OverwriteBtn)) {
    save_selected();
  }
  if (confirm_popup("###delete_state", ask_delete, Lang::DeleteBtn,
                    Lang::ConfirmDeleteState, Lang::DeleteBtn)) {
    FILEIO::RemoveFile(slot_path[sel]);
    std::string thumb = thumbnail_path_for_state(slot_path[sel]);
    SDL_RemovePath(thumb.c_str());
    refresh_state_thumbnails();
  }

  // Close button at bottom
  ImGui::Separator();
  if (ImGui::Button((const char *)Lang::CloseBtn, ImVec2(100, 0))) {
    open = false;
  }

  ImGui::End();
  if (!open) close_state_dialog();
}

void OSD::open_about_dialog() {
  show_about_dialog = true;
}

void OSD::close_about_dialog() {
  show_about_dialog = false;
}

void OSD::draw_about_dialog() {
  ImGuiViewport *viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f,
                                 viewport->Pos.y + viewport->Size.y * 0.5f),
                          ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

  bool open = true;
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse |
                           ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_AlwaysAutoResize;

  char title[128];
  snprintf(title, sizeof(title), (const char*)Lang::AboutTitle, APP_NAME_STRING);
  char window_id[160];
  snprintf(window_id, sizeof(window_id), "%s##about_dialog", title);
  if (!ImGui::Begin(window_id, &open, flags)) {
    ImGui::End();
    if (!open) close_about_dialog();
    return;
  }

  static const char *kOriginalUrl = "https://takeda-toshiya.my.coocan.jp/pc9801/index.html";
  static const char *kImGuiUrl = "https://github.com/ocornut/imgui";
  static const char *kSdlUrl = "https://www.libsdl.org";

  char version_text[64];
  snprintf(version_text, sizeof(version_text), (const char*)Lang::VersionLabel, APP_VERSION_STRING);
  char imgui_text[64];
  snprintf(imgui_text, sizeof(imgui_text), "Dear ImGui %s", ImGui::GetVersion());
  const int sdl_ver = SDL_GetVersion();
  char sdl_text[64];
  snprintf(sdl_text, sizeof(sdl_text), "SDL %d.%d.%d", SDL_VERSIONNUM_MAJOR(sdl_ver),
           SDL_VERSIONNUM_MINOR(sdl_ver), SDL_VERSIONNUM_MICRO(sdl_ver));

  // Widest line determines the dialog width so every line can be centered.
  float content_w = 260.0f;
  for (const char *t : {(const char *)Lang::BasedOn, kOriginalUrl, kImGuiUrl, kSdlUrl}) {
    content_w = (std::max)(content_w, ImGui::CalcTextSize(t).x);
  }
  ImGui::Dummy(ImVec2(content_w, 0));

  const float pad_x = ImGui::GetStyle().WindowPadding.x;
  auto center = [&](const char *text) {
    ImGui::SetCursorPosX((content_w - ImGui::CalcTextSize(text).x) * 0.5f + pad_x);
  };
  auto centered_text = [&](const char *text) {
    center(text);
    ImGui::TextUnformatted(text);
  };
  auto centered_disabled = [&](const char *text) {
    center(text);
    ImGui::TextDisabled("%s", text);
  };
  auto centered_link = [&](const char *url) {
    center(url);
    ImGui::TextLinkOpenURL(url);
  };

  ImGui::PushFont(NULL, ImGui::GetStyle().FontSizeBase * 1.6f);
  centered_text(APP_NAME_STRING);
  ImGui::PopFont();

  ImGui::Spacing();
  centered_text(version_text);
  centered_disabled(APP_COPYRIGHT_STRING);

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  centered_text(Lang::BasedOn);
  centered_link(kOriginalUrl);

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  centered_disabled(Lang::LibrariesUsed);
  ImGui::Spacing();
  centered_text(imgui_text);
  centered_link(kImGuiUrl);
  ImGui::Spacing();
  centered_text(sdl_text);
  centered_link(kSdlUrl);

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  float close_w = 100.0f;
  ImGui::SetCursorPosX((content_w - close_w) * 0.5f + pad_x);
  if (ImGui::Button((const char *)Lang::CloseBtn, ImVec2(close_w, 0))) {
    open = false;
  }

  ImGui::End();
  if (!open) close_about_dialog();
}

// Maps the OSD_CONSOLE_RED/GREEN/BLUE/INTENSITY bit attribute (set via
// set_console_text_attribute(), the same values the original Win32 console
// debugger used) to an ImGui text color.
static ImVec4 debugger_console_attr_color(unsigned short attr) {
  const float base = (attr & OSD_CONSOLE_INTENSITY) ? 1.0f : 0.6f;
  float r = (attr & OSD_CONSOLE_RED) ? base : 0.0f;
  float g = (attr & OSD_CONSOLE_GREEN) ? base : 0.0f;
  float b = (attr & OSD_CONSOLE_BLUE) ? base : 0.0f;
  if (!(attr & (OSD_CONSOLE_RED | OSD_CONSOLE_GREEN | OSD_CONSOLE_BLUE))) {
    // No color channel set (e.g. attr == 0): fall back to neutral gray
    // instead of invisible black-on-black text.
    r = g = b = (attr & OSD_CONSOLE_INTENSITY) ? 0.85f : 0.5f;
  }
  return ImVec4(r, g, b, 1.0f);
}

// Tears down the debugger console's SDL_Window/SDL_Renderer/ImGui context,
// if any currently exist. Idempotent (safe to call when nothing is open).
// Main thread only.
void OSD::destroy_debugger_window_now() {
  if (debugger_window)
    SDL_StopTextInput(debugger_window);
  if (debugger_imgui_ctx) {
    ImGuiContext *saved_ctx = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(debugger_imgui_ctx);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::SetCurrentContext(saved_ctx);
    ImGui::DestroyContext(debugger_imgui_ctx);
    debugger_imgui_ctx = nullptr;
  }
  if (debugger_renderer) {
    SDL_DestroyRenderer(debugger_renderer);
    debugger_renderer = nullptr;
  }
  if (debugger_window) {
    SDL_DestroyWindow(debugger_window);
    debugger_window = nullptr;
  }
  debugger_console_escape_down.store(false);
}

// Creates/destroys the debugger console's own SDL_Window, SDL_Renderer and
// ImGui context, as requested by open_console()/close_console() (which run
// on the debugger's background thread and only set debugger_window_state).
// Must only be called from the main thread -- called once per frame from
// draw_screen().
void OSD::process_debugger_window_requests() {
  DebuggerWindowState state = debugger_window_state.load();

  if (state == DebuggerWindowState::PendingOpen) {
    // EMU::open_debugger() switching CPUs closes the previous debugger
    // session and starts a new one synchronously, with no frame boundary
    // in between (see src/debugger.cpp) -- so close_console()'s PendingClose
    // can be silently superseded by this PendingOpen before this function
    // ever observes it. Always tear down any still-live window first so
    // it's never leaked as an orphaned, un-rendered, un-closable window.
    destroy_debugger_window_now();

    std::string title;
    {
      std::lock_guard<std::mutex> lock(debugger_window_request_mutex);
      title = debugger_window_pending_title;
    }

    debugger_window = SDL_CreateWindow(title.c_str(), 720, 480,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (debugger_window) {
      debugger_renderer = SDL_CreateRenderer(debugger_window, NULL);
    }
    if (debugger_window && debugger_renderer) {
      ImGuiContext *saved_ctx = ImGui::GetCurrentContext();
      debugger_imgui_ctx = ImGui::CreateContext();
      ImGui::SetCurrentContext(debugger_imgui_ctx);
      ImGui::GetIO().IniFilename = nullptr; // ephemeral window, no layout to persist
      // Give the debugger console the same CJK-capable font the main
      // window uses -- write_console() can display non-ASCII text (file
      // paths, symbol names) via sjis_to_utf8(), and a bare CreateContext()
      // would otherwise leave this context with only ImGui's built-in
      // ASCII-only default font.
      load_font();
      bool sdl3_ok = ImGui_ImplSDL3_InitForSDLRenderer(debugger_window, debugger_renderer);
      bool renderer_ok = sdl3_ok && ImGui_ImplSDLRenderer3_Init(debugger_renderer);
      ImGui::SetCurrentContext(saved_ctx);

      if (sdl3_ok && renderer_ok) {
        SDL_StartTextInput(debugger_window);
        debugger_window_state.store(DebuggerWindowState::Open);
      } else {
        OSD_LOG("Failed to initialize ImGui backend for debugger window (sdl3=%d renderer=%d)",
                sdl3_ok, renderer_ok);
        destroy_debugger_window_now();
        debugger_window_state.store(DebuggerWindowState::Closed);
      }
    } else {
      destroy_debugger_window_now();
      debugger_window_state.store(DebuggerWindowState::Closed);
    }
  } else if (state == DebuggerWindowState::PendingClose) {
    destroy_debugger_window_now();
    debugger_window_state.store(DebuggerWindowState::Closed);
  }
}

// Renders the Debug Main CPU / Debug Sub CPU console into its own OS
// window (debugger_window/debugger_renderer/debugger_imgui_ctx). This is a
// dumb-terminal-style widget: it does not maintain its own editable input
// buffer. Instead it forwards raw keystrokes to debugger_console_input_queue
// (drained by EMU::open_debugger's background thread via
// OSD::read_console_input), and everything visible -- including the
// in-progress command line, backspace edits, and history recall -- is
// rendered from what that thread echoes back via write_console/
// write_console_char, exactly mirroring the original console's behavior.
// Events are only ever routed here (see update_input()) while
// debugger_window has OS focus, so no manual focus check is needed.
void OSD::draw_debugger_window() {
  ImGuiContext *saved_ctx = ImGui::GetCurrentContext();
  ImGui::SetCurrentContext(debugger_imgui_ctx);

  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();

  ImGuiViewport *viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->Pos);
  ImGui::SetNextWindowSize(viewport->Size);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
  ImGui::Begin("##debugger_root", nullptr, flags);

  const float input_hint_h = ImGui::GetFrameHeightWithSpacing();
  ImGui::BeginChild("##debugger_console_log", ImVec2(0, -input_hint_h), true,
                    ImGuiWindowFlags_HorizontalScrollbar);
  {
    std::lock_guard<std::mutex> lock(debugger_console_mutex);
    ImGuiListClipper clipper;
    clipper.Begin((int)debugger_console_lines.size());
    while (clipper.Step()) {
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
        const DebuggerConsoleLine &line = debugger_console_lines[i];
        ImGui::PushStyleColor(ImGuiCol_Text, debugger_console_attr_color(line.attr));
        ImGui::TextUnformatted(line.text.c_str());
        ImGui::PopStyleColor();
      }
    }
    if (!debugger_console_pending_line.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, debugger_console_attr_color(debugger_console_cur_attr));
      ImGui::TextUnformatted(debugger_console_pending_line.c_str());
      ImGui::PopStyleColor();
    }
  }
  if (debugger_console_scroll_to_bottom) {
    ImGui::SetScrollHereY(1.0f);
    debugger_console_scroll_to_bottom = false;
  }
  ImGui::EndChild();

  ImGuiIO &io = ImGui::GetIO();
  for (int i = 0; i < io.InputQueueCharacters.Size; i++) {
    ImWchar c = io.InputQueueCharacters[i];
    if (c >= 0x20 && c < 0x7F)
      push_debugger_console_input((char)c);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))
    push_debugger_console_input('\r');
  if (ImGui::IsKeyPressed(ImGuiKey_Backspace))
    push_debugger_console_input(0x08);
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    push_debugger_console_input(0x1B);
    push_debugger_console_input('[');
    push_debugger_console_input('A');
  }
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    push_debugger_console_input(0x1B);
    push_debugger_console_input('[');
    push_debugger_console_input('B');
  }
  ImGui::TextDisabled("(type here -- commands go to the debugger thread)");

  ImGui::End();

  ImGui::Render();
  SDL_SetRenderDrawColor(debugger_renderer, 0, 0, 0, 255);
  SDL_RenderClear(debugger_renderer);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), debugger_renderer);
  SDL_RenderPresent(debugger_renderer);

  ImGui::SetCurrentContext(saved_ctx);
}

void OSD::add_extra_frames(int frames) {
  if (frames <= 0) {
    return;
  }
  emu_frames_accum += frames;
  uint64_t now = SDL_GetTicks();
  last_emu_progress_tick = now;
  if (last_emu_fps_tick == 0) {
    last_emu_fps_tick = now;
    return;
  }
  uint64_t elapsed = now - last_emu_fps_tick;
  if (elapsed >= 1000) {
    emu_fps = (float)emu_frames_accum * 1000.0f / (float)elapsed;
    emu_frames_accum = 0;
    last_emu_fps_tick = now;
  }
}

void OSD::sleep(uint32_t ms) { SDL_Delay(ms); }

void OSD::open_message_box(const _TCHAR *text) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "BubiC-8801MA", text,
                           window);
}

void OSD::show_resume_failed_message() {
  open_message_box((const char *)Lang::ResumeFailed);
}

void OSD::initialize_console() {}
void OSD::release_console() {}

// Called from the debugger's background thread. SDL window/renderer and
// ImGui context creation must happen on the main thread, so this only
// records the request; process_debugger_window_requests() (called from
// draw_screen(), main thread) does the real work on the next frame. Any
// text written via write_console() in the meantime is simply buffered and
// shows up once the window exists.
void OSD::open_console(int width, int height, const char *title) {
  {
    std::lock_guard<std::mutex> lock(debugger_console_mutex);
    debugger_console_lines.clear();
    debugger_console_pending_line.clear();
    debugger_console_input_queue.clear();
    debugger_console_cur_attr =
        OSD_CONSOLE_RED | OSD_CONSOLE_GREEN | OSD_CONSOLE_BLUE;
  }
  {
    std::lock_guard<std::mutex> lock(debugger_window_request_mutex);
    debugger_window_pending_title = title ? title : "Debugger";
  }
  debugger_console_scroll_to_bottom = true;
  debugger_window_state.store(DebuggerWindowState::PendingOpen);
}

// Same threading rule as open_console(): just request teardown, don't
// touch SDL/ImGui here. The debugger thread calls this right before it
// exits (see src/debugger.cpp), so it must not block waiting for the main
// thread -- the debugger thread needs to finish and terminate on its own
// so that EMU::close_debugger()'s join (possibly running on the main
// thread) can return; the actual window gets torn down on a later frame.
void OSD::close_console() {
  if (debugger_window_state.load() == DebuggerWindowState::Closed)
    return;
  debugger_window_state.store(DebuggerWindowState::PendingClose);
}

void OSD::close_debugger_console() { close_console(); }

// Called from the debugger's background thread (EMU::open_debugger). The
// text passed in is SJIS/CP932 (this project's _TCHAR is plain char, per
// src/common.h), so convert to UTF-8 before it reaches ImGui. A literal
// backspace (0x08) edits debugger_console_pending_line directly, matching
// how a real console erases the previously echoed character.
void OSD::write_console(const char *buffer, unsigned int length) {
  if (!buffer || length == 0)
    return;
  char sjis_buf[8192];
  unsigned int copy_len = (length < sizeof(sjis_buf) - 1) ? length : sizeof(sjis_buf) - 1;
  memcpy(sjis_buf, buffer, copy_len);
  sjis_buf[copy_len] = '\0';
  char utf8_buf[16384];
#ifndef _WIN32
  // File paths are UTF-8 here, while the memory dump emits half-width katakana
  // (0xA1-0xDF) only. A byte of 0xE0 or above therefore means UTF-8 text.
  bool is_utf8 = false;
  for (const char *p = sjis_buf; *p; p++) {
    if ((unsigned char)*p >= 0xE0) {
      is_utf8 = true;
      break;
    }
  }
  if (is_utf8) {
    memcpy(utf8_buf, sjis_buf, copy_len + 1);
  } else
#endif
  sjis_to_utf8(sjis_buf, utf8_buf, sizeof(utf8_buf));

  std::lock_guard<std::mutex> lock(debugger_console_mutex);
  for (const char *p = utf8_buf; *p; p++) {
    if (*p == '\n') {
      debugger_console_lines.push_back({debugger_console_pending_line, debugger_console_cur_attr});
      debugger_console_pending_line.clear();
      const size_t max_lines = 2000;
      if (debugger_console_lines.size() > max_lines) {
        debugger_console_lines.erase(
            debugger_console_lines.begin(),
            debugger_console_lines.begin() + (debugger_console_lines.size() - max_lines));
      }
    } else if (*p == '\r') {
      // line breaks are driven by '\n'; ignore the paired '\r'
    } else if (*p == '\x08') {
      if (!debugger_console_pending_line.empty())
        debugger_console_pending_line.pop_back();
    } else {
      debugger_console_pending_line.push_back(*p);
    }
  }
  debugger_console_scroll_to_bottom = true;
}

void OSD::write_console_char(const char *buffer, unsigned int length) {
  write_console(buffer, length);
}

void OSD::set_console_text_attribute(unsigned short attr) {
  std::lock_guard<std::mutex> lock(debugger_console_mutex);
  debugger_console_cur_attr = attr;
}

unsigned int OSD::get_console_code_page() { return 932; } // Shift-JIS, matches _TCHAR text

int OSD::read_console_input(char *buffer, unsigned int length) {
  if (!buffer || length == 0)
    return 0;
  std::lock_guard<std::mutex> lock(debugger_console_mutex);
  unsigned int count = 0;
  while (count < length && !debugger_console_input_queue.empty()) {
    buffer[count++] = debugger_console_input_queue.front();
    debugger_console_input_queue.pop_front();
  }
  return (int)count;
}

bool OSD::is_console_closed() {
  return debugger_window_state.load() == DebuggerWindowState::Closed;
}

void OSD::push_debugger_console_input(char c) {
  std::lock_guard<std::mutex> lock(debugger_console_mutex);
  if (debugger_console_input_queue.size() < 4096)
    debugger_console_input_queue.push_back(c);
}

// Called on the main thread, repeatedly, while a CPU is suspended at a
// breakpoint (see the comment on the declaration in osd.h). Pumping events
// and redrawing here is what lets the debugger console -- and the rest of
// the UI -- keep working while the emulated CPU itself is halted.
void OSD::process_waiting_in_debugger() {
  update_input();
  draw_screen();
}

void OSD::initialize_imgui() {
  OSD_LOG("initialize_imgui() starting...");
  if (imgui_initialized) {
    OSD_LOG("Already initialized, skipping");
    return;
  }

  OSD_LOG("IMGUI_CHECKVERSION()...");
  IMGUI_CHECKVERSION();

  OSD_LOG("CreateContext()...");
  ImGui::CreateContext();

  ImGuiIO &io = ImGui::GetIO();
  static std::string ini_path = std::string(get_application_path()) + "imgui.ini";
  io.IniFilename = ini_path.c_str();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  // Deliberately NOT setting ImGuiConfigFlags_NavEnableGamepad: ImGui's
  // SDL3 backend would then open/poll the same physical controller itself
  // (for menu navigation), fighting with our own exclusive SDL_Joystick
  // handle used for Joystick-to-Key and making input land only some of
  // the time.
  OSD_LOG("ImGui context created, ini_path=%s", ini_path.c_str());

  ImGui::StyleColorsDark();

  // ImGui SDL3 backend now provides framebuffer scale each frame.
  // Keep logical UI sizes unscaled here to avoid double-scaling on HiDPI.
  const float ui_scale = 1.0f;
  OSD_LOG("ImGui UI scale = %.2f", ui_scale);

  load_font();

  OSD_LOG("ImGui_ImplSDL3_InitForSDLRenderer(window=%p, renderer=%p)...", (void*)window, (void*)renderer);
  bool sdl3_init = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  OSD_LOG("ImGui_ImplSDL3_InitForSDLRenderer returned %d", sdl3_init);

  OSD_LOG("ImGui_ImplSDLRenderer3_Init(renderer=%p)...", (void*)renderer);
  bool renderer_init = ImGui_ImplSDLRenderer3_Init(renderer);
  OSD_LOG("ImGui_ImplSDLRenderer3_Init returned %d", renderer_init);

  if (sdl3_init && renderer_init) {
    imgui_initialized = true;
    OSD_LOG("ImGui initialized successfully!");
  } else {
    OSD_LOG("ImGui initialization FAILED! sdl3_init=%d, renderer_init=%d", sdl3_init, renderer_init);
  }
}

void OSD::load_font() {
  ImGuiIO &io = ImGui::GetIO();
  io.Fonts->Clear();

  const float font_size = 15.0f;

  // ------------------------------------------------------------
  // Helper
  // ------------------------------------------------------------
  auto find_font = [&](const std::vector<std::string>& paths) -> std::string {
    for (const auto& p : paths) {
      std::error_code ec;
      if (fs::exists(fs::u8path(p), ec)) {
        return p;
      }
    }
    return "";
  };

  // ------------------------------------------------------------
  // Base UI Fonts
  // ------------------------------------------------------------
  const std::vector<std::string> ui_fonts = {
#ifdef _WIN32
    "C:\\Windows\\Fonts\\segoeui.ttf",
#elif __APPLE__
    "/System/Library/Fonts/SFNS.ttf",
#else
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
#endif
  };

  // ------------------------------------------------------------
  // Japanese Fonts
  // ------------------------------------------------------------
  const std::vector<std::string> jp_fonts = {
#ifdef _WIN32
    "C:\\Windows\\Fonts\\YuGothR.ttc",
    "C:\\Windows\\Fonts\\meiryo.ttc",
    "C:\\Windows\\Fonts\\msgothic.ttc",
#elif __APPLE__
    "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc",
#else
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/ipaexfont-gothic/ipaexg.ttf",
    "/usr/share/fonts/opentype/ipafont-gothic/ipag.ttf",
    "/usr/share/fonts/truetype/takao-gothic/TakaoGothic.ttf",
    "/usr/share/fonts/truetype/vlgothic/VL-Gothic-Regular.ttf",
    "/usr/share/fonts/truetype/fonts-japanese-gothic.ttf"
#endif
  };

  // ------------------------------------------------------------
  // Chinese Fonts
  // ------------------------------------------------------------
  const std::vector<std::string> zh_fonts = {
#ifdef _WIN32
    "C:\\Windows\\Fonts\\msyh.ttc",   // Microsoft YaHei
    "C:\\Windows\\Fonts\\simsun.ttc",
#elif __APPLE__
    // PingFang.ttc on macOS 13 has a cmap that stb_truetype cannot read
    // (format 14 listed last), so prefer Hiragino Sans GB.
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    "/System/Library/Fonts/PingFang.ttc",
#else
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc"
#endif
  };

  // ------------------------------------------------------------
  // Korean Fonts
  // ------------------------------------------------------------
  const std::vector<std::string> ko_fonts = {
#ifdef _WIN32
    "C:\\Windows\\Fonts\\malgun.ttf",
#elif __APPLE__
    "/System/Library/Fonts/AppleSDGothicNeo.ttc",
#else
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
    "/usr/share/fonts/truetype/nanum/NanumBarunGothic.ttf",
    "/usr/share/fonts/truetype/unfonts-core/UnDotum.ttf",
    "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc"
#endif
  };

  // Korean fallback for non-Korean UI (only needs a few glyphs such as
  // the native name in the Language menu, so prefer a smaller font)
  std::vector<std::string> ko_fallback_fonts = ko_fonts;
#ifdef __APPLE__
  ko_fallback_fonts.insert(ko_fallback_fonts.begin(),
                           "/System/Library/Fonts/Supplemental/AppleGothic.ttf");
#endif

  ImFont* base_font = nullptr;

  // ------------------------------------------------------------
  // 1. Load Base UI Font
  // ------------------------------------------------------------
  {
    std::string ui_path = find_font(ui_fonts);

    if (!ui_path.empty()) {
      OSD_LOG("Loading base UI font: %s", ui_path.c_str());

      base_font = io.Fonts->AddFontFromFileTTF(
        ui_path.c_str(),
        font_size,
        nullptr,
        io.Fonts->GetGlyphRangesDefault()
      );
    }
  }

  // ------------------------------------------------------------
  // 2. Merge CJK Font
  // ------------------------------------------------------------
  std::vector<std::string> merged_paths;
  auto merge_font = [&](const std::vector<std::string>& paths,
                        const ImWchar* ranges,
                        const char* label) {

    std::string path = find_font(paths);

    if (path.empty()) {
      OSD_LOG("No %s font found", label);
      return;
    }

    // ImGui 1.92 loads glyphs on demand from the whole file, so merging
    // the same file twice only wastes memory.
    if (std::find(merged_paths.begin(), merged_paths.end(), path) != merged_paths.end()) {
      OSD_LOG("Skipping %s font (already merged): %s", label, path.c_str());
      return;
    }
    merged_paths.push_back(path);

    ImFontConfig cfg;
    cfg.MergeMode = (io.Fonts->Fonts.Size > 0);
    cfg.PixelSnapH = true;

    OSD_LOG("%s %s font: %s",
            cfg.MergeMode ? "Merging" : "Loading",
            label,
            path.c_str());

    io.Fonts->AddFontFromFileTTF(
      path.c_str(),
      font_size,
      &cfg,
      ranges
    );
  };

  switch (current_lang) {
    case Language::JAPANESE:
      merge_font(
        jp_fonts,
        io.Fonts->GetGlyphRangesJapanese(),
        "Japanese"
      );
      merge_font(zh_fonts, nullptr, "Chinese fallback");
      merge_font(ko_fallback_fonts, nullptr, "Korean fallback");
      break;

    case Language::CHINESE:
      merge_font(
        zh_fonts,
        io.Fonts->GetGlyphRangesChineseFull(),
        "Chinese"
      );

      // Japanese fallback for disk names etc.
      merge_font(
        jp_fonts,
        io.Fonts->GetGlyphRangesJapanese(),
        "Japanese fallback"
      );
      merge_font(ko_fallback_fonts, nullptr, "Korean fallback");
      break;

    case Language::KOREAN:
      merge_font(
        ko_fonts,
        io.Fonts->GetGlyphRangesKorean(),
        "Korean"
      );

      // Japanese fallback for disk names etc.
      merge_font(
        jp_fonts,
        io.Fonts->GetGlyphRangesJapanese(),
        "Japanese fallback"
      );
      merge_font(zh_fonts, nullptr, "Chinese fallback");
      break;

    default:
      // English UI:
      // add Japanese fallback so filenames work.
      merge_font(
        jp_fonts,
        io.Fonts->GetGlyphRangesJapanese(),
        "Japanese fallback"
      );
      merge_font(zh_fonts, nullptr, "Chinese fallback");
      merge_font(ko_fallback_fonts, nullptr, "Korean fallback");
      break;
  }

  // ------------------------------------------------------------
  // 3. Fallback
  // ------------------------------------------------------------
  if (io.Fonts->Fonts.Size == 0) {
    OSD_LOG("No fonts found, using ImGui default font");

    ImFontConfig cfg;
    cfg.SizePixels = font_size;

    io.Fonts->AddFontDefault(&cfg);
  }

  // ------------------------------------------------------------
  // ImGui 1.92+
  // Atlas upload handled automatically by renderer backend.
  // ------------------------------------------------------------
}

void OSD::release_imgui() {
  if (!imgui_initialized) return;

  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  imgui_initialized = false;
}

void OSD::initialize_mouse_icon() {
  if (!renderer || mouse_icon_texture) return;

  uint8_t pixels[11 * 16 * 4];
  for (size_t i = 0; i < sizeof(kMouseIconAlpha); i++) {
    pixels[i * 4 + 0] = 224;
    pixels[i * 4 + 1] = 224;
    pixels[i * 4 + 2] = 224;
    pixels[i * 4 + 3] = kMouseIconAlpha[i];
  }
  SDL_Surface *surface = SDL_CreateSurfaceFrom(
      11, 16, SDL_PIXELFORMAT_RGBA32, pixels, 11 * 4);
  if (!surface) {
    OSD_LOG("Failed to create mouse icon surface: %s", SDL_GetError());
    return;
  }
  mouse_icon_texture = SDL_CreateTextureFromSurface(renderer, surface);
  SDL_DestroySurface(surface);
  if (!mouse_icon_texture) {
    OSD_LOG("Failed to create mouse icon texture: %s", SDL_GetError());
  } else {
    SDL_SetTextureScaleMode(mouse_icon_texture, SDL_SCALEMODE_LINEAR);
  }
}

void OSD::release_mouse_icon() {
  if (mouse_icon_texture) {
    SDL_DestroyTexture(mouse_icon_texture);
    mouse_icon_texture = NULL;
  }
}

// Converts clipboard text (UTF-8) into the 1-byte JIS X 0201 text that
// EMU::set_auto_key_list() types in. Full-width ASCII and kana are folded to
// their half-width forms (dakuten split off as a separate character), line
// breaks become CR, and anything the PC-8801 keyboard can't type is dropped.
static std::string utf8_to_auto_key_text(const char *utf8) {
  // U+30A1..U+30F6 (katakana; hiragana is mapped onto it). Low byte is the
  // half-width code, bit 8 appends ﾞ, bit 9 appends ﾟ.
  static const uint16_t kKatakana[] = {
      0xa7, 0xb1, 0xa8, 0xb2, 0xa9, 0xb3, 0xaa, 0xb4, 0xab, 0xb5, // ァ..オ
      0xb6, 0x1b6, 0xb7, 0x1b7, 0xb8, 0x1b8, 0xb9, 0x1b9, 0xba, 0x1ba, // カ..ゴ
      0xbb, 0x1bb, 0xbc, 0x1bc, 0xbd, 0x1bd, 0xbe, 0x1be, 0xbf, 0x1bf, // サ..ゾ
      0xc0, 0x1c0, 0xc1, 0x1c1, 0xaf, 0xc2, 0x1c2, 0xc3, 0x1c3, 0xc4, 0x1c4, // タ..ド
      0xc5, 0xc6, 0xc7, 0xc8, 0xc9, // ナ..ノ
      0xca, 0x1ca, 0x2ca, 0xcb, 0x1cb, 0x2cb, 0xcc, 0x1cc, 0x2cc, // ハ..プ
      0xcd, 0x1cd, 0x2cd, 0xce, 0x1ce, 0x2ce, // ヘ..ポ
      0xcf, 0xd0, 0xd1, 0xd2, 0xd3, // マ..モ
      0xac, 0xd4, 0xad, 0xd5, 0xae, 0xd6, // ャ..ヨ
      0xd7, 0xd8, 0xd9, 0xda, 0xdb, // ラ..ロ
      0xdc, 0xdc, 0xb2, 0xb4, 0xa6, 0xdd, 0x1b3, 0xb6, 0xb9, // ヮ..ヶ
  };
  static_assert(sizeof(kKatakana) / sizeof(kKatakana[0]) == 0x30f6 - 0x30a1 + 1,
                "katakana table size");
  std::string out;
  const unsigned char *p = (const unsigned char *)utf8;
  while (*p) {
    uint32_t c;
    int len;
    if (p[0] < 0x80) { c = p[0]; len = 1; }
    else if ((p[0] & 0xe0) == 0xc0) { c = p[0] & 0x1f; len = 2; }
    else if ((p[0] & 0xf0) == 0xe0) { c = p[0] & 0x0f; len = 3; }
    else if ((p[0] & 0xf8) == 0xf0) { c = p[0] & 0x07; len = 4; }
    else { p++; continue; }
    int i = 1;
    for (; i < len && (p[i] & 0xc0) == 0x80; i++) {
      c = (c << 6) | (p[i] & 0x3f);
    }
    p += i;
    if (i < len) continue; // truncated sequence

    if (c >= 0xff01 && c <= 0xff5e) c -= 0xfee0; // full-width ASCII
    else if (c == 0x3000) c = ' ';
    else if (c == 0xa5 || c == 0xffe5) c = '\\'; // yen sign
    else if (c >= 0x3041 && c <= 0x3096) c += 0x60; // hiragana -> katakana

    if (c == '\r') {
      out += '\r';
      if (*p == '\n') p++;
    } else if (c == '\n') {
      out += '\r';
    } else if (c == '\t' || (c >= 0x20 && c <= 0x7e)) {
      out += (char)c;
    } else if (c >= 0xff61 && c <= 0xff9f) {
      out += (char)(c - 0xff61 + 0xa1); // half-width kana
    } else if (c >= 0x30a1 && c <= 0x30f6) {
      uint16_t k = kKatakana[c - 0x30a1];
      out += (char)(k & 0xff);
      if (k & 0x100) out += (char)0xde;
      if (k & 0x200) out += (char)0xdf;
    } else {
      switch (c) {
      case 0x3001: out += (char)0xa4; break; // 、
      case 0x3002: out += (char)0xa1; break; // 。
      case 0x300c: out += (char)0xa2; break; // 「
      case 0x300d: out += (char)0xa3; break; // 」
      case 0x30fb: out += (char)0xa5; break; // ・
      case 0x30fc: out += (char)0xb0; break; // ー
      case 0x309b: out += (char)0xde; break; // ゛
      case 0x309c: out += (char)0xdf; break; // ゜
      default: break;
      }
    }
  }
  return out;
}

void OSD::start_paste() {
  if (!emu || !SDL_HasClipboardText()) return;
  char *text = SDL_GetClipboardText();
  if (!text) return;
  std::string buf = utf8_to_auto_key_text(text);
  SDL_free(text);
  if (buf.empty()) return;
  emu->stop_auto_key();
  emu->set_auto_key_list(&buf[0], (int)buf.size());
  emu->start_auto_key();
}

void OSD::stop_paste() {
  if (!emu) return;
  emu->stop_auto_key();
  // Drop what's left, or the next romaji keystroke (which restarts auto-key
  // playback) would resume typing the rest of the pasted text.
  emu->get_auto_key_buffer()->clear();
}

bool OSD::draw_menu_contents() {
    bool menu_tree_open = false;
    if (ImGui::BeginMenu(Lang::Control)) {
      menu_tree_open = true;
      if (ImGui::MenuItem(Lang::Reset)) {
        if (emu) emu->reset();
      }
      ImGui::Separator();
      if (ImGui::MenuItem("CPU x0.25", NULL, config.cpu_power == 0.25f)) { config.cpu_power = 0.25f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x0.5", NULL, config.cpu_power == 0.5f)) { config.cpu_power = 0.5f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x1", NULL, config.cpu_power == 1.0f)) { config.cpu_power = 1.0f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x2", NULL, config.cpu_power == 2.0f)) { config.cpu_power = 2.0f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x4", NULL, config.cpu_power == 4.0f)) { config.cpu_power = 4.0f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x8", NULL, config.cpu_power == 8.0f)) { config.cpu_power = 8.0f; if(vm) vm->update_config(); }
      if (ImGui::MenuItem("CPU x16", NULL, config.cpu_power == 16.0f)) { config.cpu_power = 16.0f; if(vm) vm->update_config(); }
      // 録画中は早送りしない（音声基準の同期が崩れるため）
      if (ImGui::MenuItem(Lang::FullSpeed, NULL, config.full_speed, !now_record_video)) { config.full_speed = !config.full_speed; }
      ImGui::Separator();
      if (ImGui::MenuItem(Lang::Paste, NULL, false, emu != NULL)) {
        start_paste();
      }
      if (ImGui::MenuItem(Lang::StopPaste, NULL, false,
                          emu && emu->is_auto_key_running())) {
        stop_paste();
      }
      if (ImGui::MenuItem(Lang::RomajiToKana, NULL, config.romaji_to_kana)) {
        // EMU::key_char only runs its start/end (1/0) handling while
        // config.romaji_to_kana reads true, so the flag must still be true
        // when we ask it to release the kana lock and flush pending state
        // on the way OFF; flip it to false only after that runs.
        if (config.romaji_to_kana) {
          if (emu) emu->key_char(0);
          config.romaji_to_kana = false;
        } else {
          config.romaji_to_kana = true;
          if (emu) emu->key_char(1);
        }
      }
      ImGui::Separator();
      if (ImGui::MenuItem(Lang::StateDialogMenu)) {
        open_state_dialog();
      }
      ImGui::Separator();
      if (ImGui::MenuItem(Lang::Exit)) {
        terminated = true;
      }
      ImGui::EndMenu();
    }

    for (int drv = 0; drv < 2; drv++) {
      char menu_label[16];
      snprintf(menu_label, sizeof(menu_label), drv == 0 ? "FD1" : "FD2");

      if (ImGui::BeginMenu(menu_label)) {
        menu_tree_open = true;
        if (ImGui::MenuItem(Lang::Insert)) { select_file(drv); }
        if (ImGui::MenuItem(Lang::Eject)) {
          if (vm) {
            vm->is_floppy_disk_protected(drv, false); // Clear write protect on eject
            vm->close_floppy_disk(drv);
          }
          if (drv == 0) fd1_path[0] = '\0'; else fd2_path[0] = '\0';
          if (emu) {
            emu->floppy_disk_status[drv].path[0] = '\0';
            emu->d88_file[drv].path[0] = '\0';
          }
        }
        if (ImGui::MenuItem(Lang::InsertBlank2D)) { select_save_file(drv, 0x00); }
        if (ImGui::MenuItem(Lang::InsertBlank2HD)) { select_save_file(drv, 0x20); }
        ImGui::Separator(); // ----
        bool inserted = (vm && vm->is_floppy_disk_inserted(drv));
        if (ImGui::MenuItem(Lang::WriteProtected, NULL, (vm && vm->is_floppy_disk_protected(drv)), inserted)) {
          if(vm) vm->is_floppy_disk_protected(drv, !vm->is_floppy_disk_protected(drv));
        }
        if (ImGui::MenuItem(Lang::CorrectTiming, NULL, config.correct_disk_timing[drv])) {
          config.correct_disk_timing[drv] = !config.correct_disk_timing[drv];
          if(vm) vm->update_config();
        }
        if (ImGui::MenuItem(Lang::IgnoreCRC, NULL, config.ignore_disk_crc[drv])) {
          config.ignore_disk_crc[drv] = !config.ignore_disk_crc[drv];
          if(vm) vm->update_config();
        }
        ImGui::Separator(); // ----

        if (emu && emu->floppy_disk_status[drv].path[0] != '\0') {
          // D88ファイル名を表示
          fs::path p(tchar_to_char(emu->floppy_disk_status[drv].path));
          std::string filename_utf8 = path_to_utf8(p.filename());
          ImGui::TextDisabled("%s", filename_utf8.c_str());

          // イメージ（バンク）一覧をメインメニューに直接表示
          if (emu->d88_file[drv].bank_num > 1) {
            ImGui::Separator(); // ----
            for (int b = 0; b < emu->d88_file[drv].bank_num; b++) {
              const _TCHAR* b_name = emu->d88_file[drv].disk_name[b];
              char b_label[160];
              if (b_name[0] != '\0') {
                snprintf(b_label, sizeof(b_label), "%s", tchar_to_char(b_name));
              } else {
                snprintf(b_label, sizeof(b_label), (const char*)Lang::ImageN, b + 1);
              }
              if (ImGui::MenuItem(b_label, NULL, emu->d88_file[drv].cur_bank == b)) {
                if (vm) vm->open_floppy_disk(drv, emu->d88_file[drv].path, b);
                emu->floppy_disk_status[drv].bank = b;
                emu->d88_file[drv].cur_bank = b;
              }
            }
          }
        } else {
          ImGui::TextDisabled("%s", (const char*)Lang::NoDiskInserted);
        }

        ImGui::Separator(); // ----
        // 最近使ったファイル（ドライブごとに独立）
        if (ImGui::BeginMenu(Lang::RecentDisks)) {
          for (int i = 0; i < MAX_HISTORY; i++) {
            if (config.recent_floppy_disk_path[drv][i][0] == '\0') break;
            const _TCHAR* r_path = config.recent_floppy_disk_path[drv][i];

            // 表示名はD88ファイル名のみ、ID衝突回避のために##indexを付加
            fs::path p(tchar_to_char(r_path));
            std::string filename_utf8 = path_to_utf8(p.filename());
            char label[512];
            snprintf(label, sizeof(label), "%s##recent_%d", filename_utf8.c_str(), i);

            if (ImGui::MenuItem(label)) {
              if (vm) {
                vm->open_floppy_disk(drv, r_path, 0);
                if (drv == 0) my_tcscpy_s(fd1_path, _MAX_PATH, utf8_path_to_tchar(filename_utf8.c_str()));
                else my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(filename_utf8.c_str()));

                if (emu) {
                  my_tcscpy_s(emu->floppy_disk_status[drv].path, _MAX_PATH, r_path);
                  emu->floppy_disk_status[drv].bank = 0;
                  int banks = get_disk_names(tchar_to_char(r_path), drv, emu);
                  emu->d88_file[drv].cur_bank = 0;

                  // FD1選択時、FD2が空なら2番目のイメージを自動装填
                  if (drv == 0 && fd2_path[0] == '\0' && banks >= 2) {
                    vm->open_floppy_disk(1, r_path, 1);
                    my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(filename_utf8.c_str()));
                    my_tcscpy_s(emu->floppy_disk_status[1].path, _MAX_PATH, r_path);
                    emu->floppy_disk_status[1].bank = 1;
                    get_disk_names(tchar_to_char(r_path), 1, emu);
                    emu->d88_file[1].cur_bank = 1;
                    // 自動装填した分も履歴に追加
                    add_recent_disk(r_path, 1);
                  }
                }
              }
              add_recent_disk(r_path, drv);
            }
          }
          ImGui::EndMenu();
        }
        ImGui::EndMenu();
      }
    }

    if (ImGui::BeginMenu("CMT")) {
      menu_tree_open = true;
      bool tape_inserted = (vm && vm->is_tape_inserted(0));
      if (ImGui::MenuItem(Lang::Play)) { select_tape_file(true); }
      if (ImGui::MenuItem(Lang::Rec)) { select_tape_file(false); }
      if (ImGui::MenuItem(Lang::Eject, NULL, false, tape_inserted)) {
        if (vm) vm->close_tape(0);
        if (emu) emu->tape_status[0].path[0] = '\0';
      }
      ImGui::Separator(); // ----

      if (tape_inserted && emu && emu->tape_status[0].path[0] != '\0') {
        fs::path p(tchar_to_char(emu->tape_status[0].path));
        std::string filename_utf8 = path_to_utf8(p.filename());
        if (emu->tape_status[0].play) {
          ImGui::TextDisabled("%s", filename_utf8.c_str());
        } else {
          ImGui::TextDisabled("%s %s", filename_utf8.c_str(), (const char*)Lang::Recording);
        }
      } else {
        ImGui::TextDisabled("%s", (const char*)Lang::NoTapeInserted);
      }

      ImGui::Separator(); // ----
      if (ImGui::BeginMenu(Lang::RecentTapes)) {
        for (int i = 0; i < MAX_HISTORY; i++) {
          if (config.recent_tape_path[0][i][0] == '\0') break;
          const _TCHAR* r_path = config.recent_tape_path[0][i];

          fs::path p(tchar_to_char(r_path));
          std::string filename_utf8 = path_to_utf8(p.filename());
          char label[512];
          snprintf(label, sizeof(label), "%s##recent_tape_%d", filename_utf8.c_str(), i);

          if (ImGui::MenuItem(label)) {
            insert_tape(tchar_path_to_utf8(r_path), true);
          }
        }
        ImGui::EndMenu();
      }
      ImGui::EndMenu();
    }

#ifdef USE_COMPACT_DISC
    if (ImGui::BeginMenu("CD", vm && vm->is_compact_disc_connected(0))) {
      menu_tree_open = true;
      bool cd_inserted = (vm && vm->is_compact_disc_inserted(0));
      if (ImGui::MenuItem(Lang::InsertDisc)) { select_cd_file(); }
      if (ImGui::MenuItem(Lang::Eject, NULL, false, cd_inserted)) {
        if (vm) vm->close_compact_disc(0);
        if (emu) emu->compact_disc_status[0].path[0] = '\0';
      }
      ImGui::Separator(); // ----

      if (cd_inserted && emu && emu->compact_disc_status[0].path[0] != '\0') {
        fs::path p(tchar_to_char(emu->compact_disc_status[0].path));
        ImGui::TextDisabled("%s", path_to_utf8(p.filename()).c_str());
      } else {
        ImGui::TextDisabled("%s", (const char*)Lang::NoDiscInserted);
      }

      ImGui::Separator(); // ----
      if (ImGui::BeginMenu(Lang::RecentDiscs)) {
        for (int i = 0; i < MAX_HISTORY; i++) {
          if (config.recent_compact_disc_path[0][i][0] == '\0') break;
          const _TCHAR* r_path = config.recent_compact_disc_path[0][i];

          fs::path p(tchar_to_char(r_path));
          std::string filename_utf8 = path_to_utf8(p.filename());
          char label[512];
          snprintf(label, sizeof(label), "%s##recent_cd_%d", filename_utf8.c_str(), i);

          if (ImGui::MenuItem(label)) {
            insert_cd(tchar_path_to_utf8(r_path));
          }
        }
        ImGui::EndMenu();
      }
      ImGui::EndMenu();
    }
#endif

    if (ImGui::BeginMenu(Lang::Device)) {
      menu_tree_open = true;
      if (ImGui::BeginMenu(Lang::Boot)) {
        // The CD BIOS only runs in N88-V2 mode, so the other modes drop the
        // CD-ROM boot device back to Auto.
        auto leave_cd_boot = []() {
#ifdef USE_COMPACT_DISC
          if (config.dipswitch & DIPSWITCH_BOOT_CD) config.dipswitch &= ~DIPSWITCH_BOOT_MASK;
#endif
        };
        if (ImGui::MenuItem("N88-V1(S) mode", NULL, config.boot_mode == MODE_PC88_V1S)) { config.boot_mode = MODE_PC88_V1S; leave_cd_boot(); if(emu) emu->reset(); }
        if (ImGui::MenuItem("N88-V1(H) mode", NULL, config.boot_mode == MODE_PC88_V1H)) { config.boot_mode = MODE_PC88_V1H; leave_cd_boot(); if(emu) emu->reset(); }
        // V2+CD (MODE_PC88_V2CD) is picked at reset from the boot device.
        if (ImGui::MenuItem("N88-V2 mode", NULL, config.boot_mode == MODE_PC88_V2 || config.boot_mode == MODE_PC88_V2CD)) { config.boot_mode = MODE_PC88_V2; if(emu) emu->reset(); }
        if (ImGui::MenuItem("N mode", NULL, config.boot_mode == MODE_PC88_N)) { config.boot_mode = MODE_PC88_N; leave_cd_boot(); if(emu) emu->reset(); }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::BootDevice)) {
        const uint32_t boot_mask = DIPSWITCH_BOOT_MASK;
        const uint32_t boot_dev = config.dipswitch & boot_mask;
        if (ImGui::MenuItem(Lang::BootDeviceAuto, NULL, boot_dev == 0)) { config.dipswitch &= ~boot_mask; if(emu) emu->reset(); }
        if (ImGui::MenuItem(Lang::BootDeviceRom, NULL, boot_dev == DIPSWITCH_BOOT_ROM)) { config.dipswitch = (config.dipswitch & ~boot_mask) | DIPSWITCH_BOOT_ROM; if(emu) emu->reset(); }
        if (ImGui::MenuItem(Lang::BootDeviceDisk, NULL, boot_dev == DIPSWITCH_BOOT_DISK)) { config.dipswitch = (config.dipswitch & ~boot_mask) | DIPSWITCH_BOOT_DISK; if(emu) emu->reset(); }
#ifdef USE_COMPACT_DISC
        {
          // Without CDBIOS.ROM the VM silently behaves like plain V2 mode.
          const bool cd_connected = (vm && vm->is_compact_disc_connected(0));
          const bool cdbios_present = is_cdbios_present();
          const bool cd_ready = cd_connected && cdbios_present;
          if (ImGui::MenuItem(Lang::BootDeviceCd, NULL, boot_dev == DIPSWITCH_BOOT_CD, cd_ready)) {
            config.dipswitch = (config.dipswitch & ~boot_mask) | DIPSWITCH_BOOT_CD;
            if (config.boot_mode != MODE_PC88_V2CD) config.boot_mode = MODE_PC88_V2;
            if(emu) emu->reset();
          }
          if (!cd_connected) {
            ImGui::SetItemTooltip("%s", (const char*)Lang::CdDriveUnavailable);
          } else if (!cdbios_present) {
            ImGui::SetItemTooltip("%s", (const char*)Lang::CdBiosMissing);
          }
        }
#endif
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::CPU)) {
        if (ImGui::MenuItem("Z80 8MHz", NULL, config.cpu_type == 0)) { config.cpu_type = 0; if(vm) vm->update_config(); }
        if (ImGui::MenuItem("Z80 4MHz", NULL, config.cpu_type == 1)) { config.cpu_type = 1; if(vm) vm->update_config(); }
        if (ImGui::MenuItem("Z80 8MHz (FE2/MC)", NULL, config.cpu_type == 2)) { config.cpu_type = 2; if(vm) vm->update_config(); }
        ImGui::Separator();
        // DIP switch read at reset, so apply it by resetting
        if (ImGui::MenuItem(Lang::MemoryWait, NULL, (config.dipswitch & DIPSWITCH_MEMWAIT) != 0)) {
          config.dipswitch ^= DIPSWITCH_MEMWAIT;
          if(emu) emu->reset();
        }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::Sound)) {
        bool is_opna = (config.sound_type == 0 || config.sound_type == 4 || config.sound_type == 5);
        if (ImGui::MenuItem("SOUND BOARD II", NULL, is_opna)) {
          config.sound_type = is_opna ? 1 : 0; // Toggle between OPNA(0) and OPN(1)
          if(emu) emu->reset();
        }
#ifdef SUPPORT_PC88_PCG8100
        // The board's devices are created with the VM: reset rebuilds it
        if (ImGui::MenuItem("PCG-8100", NULL, (config.option_switch & OPTION_SWITCH_PCG8100) != 0)) {
          config.option_switch ^= OPTION_SWITCH_PCG8100;
          if(emu) emu->reset();
        }
#endif
        ImGui::EndMenu();
      }
#ifdef USE_EXRAM_BANKS
      if (ImGui::BeginMenu(Lang::ExtRam)) {
        // 32KB banks; changing the size resets the machine
        static const struct { int banks; const char* label; } ext_ram_sizes[] = {
          {0, NULL}, {4, "128KB"}, {8, "256KB"}, {16, "512KB"},
        };
        for (const auto& e : ext_ram_sizes) {
          const char* label = e.label ? e.label : (const char*)Lang::ExtRamNone;
          if (ImGui::MenuItem(label, NULL, config.exram_banks == e.banks) && config.exram_banks != e.banks) {
            config.exram_banks = e.banks;
            if(emu) emu->reset();
          }
        }
        ImGui::EndMenu();
      }
#endif
      if (ImGui::BeginMenu(Lang::Display)) {
        if (ImGui::MenuItem(Lang::HighResolution, NULL, config.monitor_type == 0)) { config.monitor_type = 0; if(vm) vm->update_config(); }
        if (ImGui::MenuItem(Lang::Standard, NULL, config.monitor_type == 1)) { config.monitor_type = 1; if(vm) vm->update_config(); }
        ImGui::Separator();
        if (ImGui::MenuItem(Lang::ScanlineAuto, NULL, config.scan_line_auto)) { config.scan_line_auto = !config.scan_line_auto; if(vm) vm->update_config(); }
        if (ImGui::MenuItem(Lang::Scanline, NULL, config.scan_line)) { config.scan_line = !config.scan_line; if(vm) vm->update_config(); }
        ImGui::Separator();
        if (ImGui::MenuItem(Lang::IgnorePalette, NULL, (config.dipswitch & (1 << 5)) != 0)) {
          config.dipswitch ^= (1 << 5); if(vm) vm->update_config();
        }
        ImGui::EndMenu();
      }
#ifdef SUPPORT_QUASIS88_CMT
      if (ImGui::BeginMenu(Lang::SpecialFeatures)) {
        if (ImGui::MenuItem(Lang::QuasiCmt, NULL, (config.dipswitch & DIPSWITCH_QUASIS88_CMT) != 0)) {
          config.dipswitch ^= DIPSWITCH_QUASIS88_CMT; if(vm) vm->update_config();
        }
        ImGui::EndMenu();
      }
#endif
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(Lang::Host)) {
      menu_tree_open = true;
      char about_menu_label[128];
      snprintf(about_menu_label, sizeof(about_menu_label), (const char*)Lang::AboutMenu, APP_NAME_STRING);
      if (ImGui::MenuItem(about_menu_label)) {
        open_about_dialog();
      }
      ImGui::Separator();
      if (ImGui::BeginMenu(Lang::Screen)) {
        if (ImGui::MenuItem(Lang::Fullscreen, NULL, (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN))) {
          request_fullscreen(!(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
        }
        ImGui::Separator();
        if (ImGui::MenuItem("x1.0", NULL, config.window_scale_idx == 0)) { config.window_scale_idx = 0; update_window_scale(); }
        if (ImGui::MenuItem("x1.5", NULL, config.window_scale_idx == 1)) { config.window_scale_idx = 1; update_window_scale(); }
        if (ImGui::MenuItem("x2.0", NULL, config.window_scale_idx == 2)) { config.window_scale_idx = 2; update_window_scale(); }
        if (ImGui::MenuItem("x2.5", NULL, config.window_scale_idx == 3)) { config.window_scale_idx = 3; update_window_scale(); }
        if (ImGui::MenuItem("x3.0", NULL, config.window_scale_idx == 4)) { config.window_scale_idx = 4; update_window_scale(); }
        ImGui::Separator();
        if (ImGui::BeginMenu(Lang::ScreenFilter)) {
          // One choice: an SDL scale mode, or the RGB filter (which picks its
          // own scale mode). screen_scale_mode is kept while RGB is on so
          // switching back restores it.
          const bool rgb = config.filter_type == SCREEN_FILTER_RGB;
          if (ImGui::MenuItem(Lang::ScaleNearest, NULL, !rgb && config.screen_scale_mode == 0)) { config.filter_type = SCREEN_FILTER_NONE; config.screen_scale_mode = 0; }
          if (ImGui::MenuItem(Lang::ScaleLinear, NULL, !rgb && config.screen_scale_mode == 1)) { config.filter_type = SCREEN_FILTER_NONE; config.screen_scale_mode = 1; }
          if (ImGui::MenuItem(Lang::ScalePixelArt, NULL, !rgb && config.screen_scale_mode == 2)) { config.filter_type = SCREEN_FILTER_NONE; config.screen_scale_mode = 2; }
          if (ImGui::MenuItem(Lang::RgbFilter, NULL, rgb)) { config.filter_type = SCREEN_FILTER_RGB; }
          ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(Lang::SaveScreenshot)) { show_screenshot_dialog(); }
        ensure_ffmpeg_checked();
        if (video_rec.is_finalizing()) {
          ImGui::MenuItem(Lang::ConvertingVideo, NULL, false, false);
        } else if (now_record_video) {
          if (ImGui::MenuItem(Lang::StopRecordVideo)) { stop_record_video(); }
        } else if (now_record_sound) {
          // 録音と録画は排他
          ImGui::BeginMenu(Lang::RecordVideo, false);
        } else if (ffmpeg_exe.empty()) {
          ImGui::BeginMenu(Lang::RecordVideo, false);
          ImGui::MenuItem(Lang::FfmpegNotFound, NULL, false, false);
        } else if (ImGui::BeginMenu(Lang::RecordVideo)) {
          static const int fps_list[] = {60, 30, 15};
          for (int f : fps_list) {
            char label[16];
            snprintf(label, sizeof(label), "%dfps...", f);
            if (ImGui::MenuItem(label)) { start_record_video(f); }
          }
          ImGui::EndMenu();
        }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::Input)) {
        if (ImGui::MenuItem(Lang::EnableMouseInput, NULL,
                            config.mouse_enabled)) {
          config.mouse_enabled = !config.mouse_enabled;
          if (!config.mouse_enabled) disable_mouse();
          if (vm) vm->update_config();
        }
        ImGui::MenuItem(Lang::ReleaseMouseCaptureHint, NULL, false, false);
        if (ImGui::BeginMenu(Lang::MouseMode, config.mouse_enabled)) {
          if (ImGui::MenuItem(Lang::Mouse, NULL, config.joystick_type == 1)) {
            disable_mouse();
            config.joystick_type = 1;
            if (vm) vm->update_config();
          }
          if (ImGui::MenuItem(Lang::MouseAsJoystick, NULL,
                              config.joystick_type == 2)) {
            disable_mouse();
            config.joystick_type = 2;
            if (vm) vm->update_config();
          }
          ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(Lang::MouseSensitivity,
                             config.mouse_enabled)) {
          static const int sensitivity_values[] = {50, 75, 100, 150, 200, 300};
          static const char *sensitivity_labels[] = {
              "0.5x", "0.75x", "1.0x", "1.5x", "2.0x", "3.0x"
          };
          for (int i = 0; i < 6; i++) {
            if (ImGui::MenuItem(sensitivity_labels[i], NULL,
                                config.mouse_sensitivity == sensitivity_values[i])) {
              config.mouse_sensitivity = sensitivity_values[i];
            }
          }
          ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(Lang::MapCursorToNumpad, NULL, config.cursor_as_numpad)) {
          config.cursor_as_numpad = !config.cursor_as_numpad;
        }
        if (ImGui::MenuItem(Lang::MapDigitToNumpad, NULL, config.digit_as_numpad)) {
          config.digit_as_numpad = !config.digit_as_numpad;
        }
        ImGui::Separator();
        if (ImGui::BeginMenu(Lang::KeyboardLayout)) {
          if (ImGui::MenuItem(Lang::KeyboardLayoutUS, NULL, !config.jis_keyboard)) {
            config.jis_keyboard = false;
          }
          if (ImGui::MenuItem(Lang::KeyboardLayoutJIS, NULL, config.jis_keyboard)) {
            config.jis_keyboard = true;
          }
          ImGui::EndMenu();
        }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::Sound)) {
        static const int frequency_values[5] = {
            44100, 48000, 55467, 88200, 96000
        };
        static const char *frequency_labels[5] = {
            "44100 Hz", "48000 Hz", "55467 Hz", "88200 Hz", "96000 Hz"
        };
        static const int latency_values_ms[5] = {50, 100, 200, 300, 400};
        static const char *latency_labels[5] = {
            "50 ms", "100 ms", "200 ms", "300 ms", "400 ms"
        };

        int freq_index = config.sound_frequency;
        if (freq_index < 0 || freq_index >= 5) {
          freq_index = 2;
        }
        int latency_index = config.sound_latency;
        if (latency_index < 0 || latency_index >= 5) {
          latency_index = 1;
        }

        if (requested_audio_rate <= 0) {
          requested_audio_rate = frequency_values[freq_index];
        }
        if (requested_audio_latency_ms <= 0) {
          requested_audio_latency_ms = latency_values_ms[latency_index];
        }

        // 録音・録画中は音声の出力設定を変えさせない。周波数が変わると録音・録画は
        // 止まり、遅延の変更も VM の音声バッファを作り直す（溜まっていた音が欠け、
        // 失敗すると別の周波数に切り替わることもある）
        const bool sound_output_locked = now_record_sound || now_record_video;
        if (ImGui::BeginMenu(Lang::SamplingFrequency)) {
          for (int i = 0; i < 5; i++) {
            if (ImGui::MenuItem(frequency_labels[i], NULL,
                                config.sound_frequency == i,
                                !sound_output_locked)) {
              if (config.sound_frequency != i) {
                const int prev_freq = config.sound_frequency;
                const int prev_latency = config.sound_latency;
                const int requested_rate = frequency_values[i];
                const int requested_latency =
                    latency_values_ms[(config.sound_latency >= 0 &&
                                       config.sound_latency < 5)
                                          ? config.sound_latency
                                          : 1];
                requested_audio_rate = requested_rate;
                requested_audio_latency_ms = requested_latency;
                config.sound_frequency = i;
                if (emu) {
                  bool ok = emu->apply_host_sound_settings();
                  if (!ok) {
                    config.sound_frequency = prev_freq;
                    config.sound_latency = prev_latency;
                    continue;
                  }
                }
              }
            }
          }
          ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(Lang::AudioLatency)) {
          for (int i = 0; i < 5; i++) {
            if (ImGui::MenuItem(latency_labels[i], NULL,
                                config.sound_latency == i,
                                !sound_output_locked)) {
              if (config.sound_latency != i) {
                const int prev_freq = config.sound_frequency;
                const int prev_latency = config.sound_latency;
                const int requested_rate =
                    frequency_values[(config.sound_frequency >= 0 &&
                                      config.sound_frequency < 5)
                                         ? config.sound_frequency
                                         : 2];
                const int requested_latency = latency_values_ms[i];
                requested_audio_rate = requested_rate;
                requested_audio_latency_ms = requested_latency;
                config.sound_latency = i;
                if (emu) {
                  bool ok = emu->apply_host_sound_settings();
                  if (!ok) {
                    config.sound_frequency = prev_freq;
                    config.sound_latency = prev_latency;
                    continue;
                  }
                }
              }
            }
          }
          ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(Lang::RealtimeMix, NULL,
                            config.sound_strict_rendering)) {
          config.sound_strict_rendering = true;
        }
        if (ImGui::MenuItem(Lang::LightWeightMix, NULL,
                            !config.sound_strict_rendering)) {
          config.sound_strict_rendering = false;
        }
        ImGui::Separator();
        if (now_record_sound) {
          if (ImGui::MenuItem(Lang::StopRecordSound)) { stop_record_sound(); }
        } else if (ImGui::MenuItem(Lang::RecordSound, NULL, false,
                                   !now_record_video &&
                                       !video_rec.is_finalizing())) {
          // 録音と録画（MP4 への変換中も含む）は排他
          start_record_sound();
        }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Lang::System)) {
        ImGui::MenuItem(Lang::ResetOnDD, NULL, &config.reset_on_dd);
#ifdef USE_STATE
        ImGui::MenuItem(Lang::ResumeOnLaunch, NULL, &config.resume_on_launch);
#endif
        ImGui::EndMenu();
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(Lang::Debug)) {
      menu_tree_open = true;
      if (ImGui::MenuItem(Lang::DumpMemory)) {
        if (vm) {
          std::string home = get_home_directory();
          pending_memdump = true;
          native_dialog_open = true;
          SDL_ShowOpenFolderDialog([](void *userdata, const char * const *filelist, int filter) {
            OSD *osd = static_cast<OSD*>(userdata);
            if (filelist && filelist[0]) {
              osd->pending_memdump_dir = filelist[0];
            } else {
              osd->pending_memdump = false;
            }
            osd->native_dialog_open = false;
          }, this, window, home.c_str(), false);
        }
      }
#ifdef USE_DEBUGGER
      ImGui::Separator();
      {
        bool sub_cpu_available = emu && emu->is_debugger_enabled(1);
        bool debugging_main = emu && emu->now_debugging &&
                              emu->debugger_thread_param.cpu_index == 0;
        bool debugging_sub = emu && emu->now_debugging &&
                             emu->debugger_thread_param.cpu_index == 1;
        if (ImGui::MenuItem(Lang::DebugMainCpu, NULL, debugging_main)) {
          if (emu)
            emu->open_debugger(0);
        }
        ImGui::BeginDisabled(!sub_cpu_available);
        if (ImGui::MenuItem(Lang::DebugSubCpu, NULL, debugging_sub)) {
          if (emu)
            emu->open_debugger(1);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!(emu && emu->now_debugging));
        if (ImGui::MenuItem(Lang::CloseDebugger)) {
          if (emu)
            emu->close_debugger();
        }
        ImGui::EndDisabled();
      }
#endif
      ImGui::Separator();
      if (ImGui::MenuItem(Lang::MuteFM, NULL, config.sound_mute_fm)) {
        config.sound_mute_fm = !config.sound_mute_fm;
        if (vm)
          vm->update_mute();
      }
      if (ImGui::MenuItem(Lang::MuteSSG, NULL, config.sound_mute_ssg)) {
        config.sound_mute_ssg = !config.sound_mute_ssg;
        if (vm)
          vm->update_mute();
      }
      if (ImGui::MenuItem(Lang::MuteADPCM, NULL, config.sound_mute_adpcm)) {
        config.sound_mute_adpcm = !config.sound_mute_adpcm;
        if (vm)
          vm->update_mute();
      }
      if (ImGui::MenuItem(Lang::MuteRhythm, NULL, config.sound_mute_rhythm)) {
        config.sound_mute_rhythm = !config.sound_mute_rhythm;
        if (vm)
          vm->update_mute();
      }
      ImGui::Separator();
      if (ImGui::BeginMenu(Lang::LanguageLabel)) {
        auto select_language = [&](const char *label, Language lang) {
          if (ImGui::MenuItem(label, NULL, current_lang == lang) && current_lang != lang) {
            pending_lang = lang;
            language_change_pending = true;
          }
        };
        select_language(Lang::LangEn, Language::ENGLISH);
        select_language(Lang::LangJp, Language::JAPANESE);
        select_language(Lang::LangZh, Language::CHINESE);
        select_language(Lang::LangKo, Language::KOREAN);
        select_language(Lang::LangEs, Language::SPANISH);
        select_language(Lang::LangFr, Language::FRENCH);
        select_language(Lang::LangIt, Language::ITALIAN);
        select_language(Lang::LangDe, Language::GERMAN);
        ImGui::EndMenu();
      }
      ImGui::EndMenu();
    }
    return menu_tree_open;
}

void OSD::draw_menu() {
  if (!show_menu) return;

  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();

  if (ImGui::BeginMainMenuBar()) {
    (void)draw_menu_contents();
    ImGui::EndMainMenuBar();
  }

  ImGui::Render();
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
}

void OSD::select_file(int drive) {
  pending_drive = drive;
  static const SDL_DialogFileFilter filters[] = {
    { "Disk Images", "d88;D88;d77;D77;2hd;2HD;2d;2D" },
    { "All Files", "*" },
  };
  std::string default_loc = tchar_path_to_utf8(config.last_browser_path);
  if (default_loc.empty()) default_loc = get_home_directory();
  native_dialog_open = true;
  SDL_ShowOpenFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      osd->pending_insert_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 2, default_loc.c_str(), false);
}

void OSD::process_pending_insert() {
  if (pending_insert_path.empty()) return;

  std::string full_path = pending_insert_path;
  pending_insert_path.clear();

  // Update last_browser_path from the selected file's directory
  fs::path selected_dir = utf8_to_fs_path(full_path.c_str()).parent_path();
  std::string dir_utf8 = path_to_utf8(selected_dir);
  my_tcscpy_s(config.last_browser_path, _MAX_PATH, utf8_path_to_tchar(dir_utf8.c_str()));

  fs::path file_p = utf8_to_fs_path(full_path.c_str());
  std::string display_name = path_to_utf8(file_p.filename());

  if (pending_drive == 0) {
    // FD1: Always insert the first image (Bank 0)
    if (vm) {
      vm->open_floppy_disk(0, utf8_path_to_tchar(full_path.c_str()), 0);
      my_tcscpy_s(fd1_path, _MAX_PATH, utf8_path_to_tchar(display_name.c_str()));

      if (emu) {
        my_tcscpy_s(emu->floppy_disk_status[0].path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
        emu->floppy_disk_status[0].bank = 0;
        int banks = get_disk_names(full_path.c_str(), 0, emu);
        emu->d88_file[0].cur_bank = 0;

        // If FD2 is empty and file has a second image, insert Bank 1 to FD2
        if (fd2_path[0] == '\0' && banks >= 2) {
          vm->open_floppy_disk(1, utf8_path_to_tchar(full_path.c_str()), 1);
          my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(display_name.c_str()));
          if (emu) {
            my_tcscpy_s(emu->floppy_disk_status[1].path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
            emu->floppy_disk_status[1].bank = 1;
            get_disk_names(full_path.c_str(), 1, emu);
            emu->d88_file[1].cur_bank = 1;
            add_recent_disk(utf8_path_to_tchar(full_path.c_str()), 1);
          }
        }
      }
      add_recent_disk(utf8_path_to_tchar(full_path.c_str()), 0);
    }
  } else {
    // FD2: Always insert the first image (Bank 0)
    if (vm) {
      vm->open_floppy_disk(1, utf8_path_to_tchar(full_path.c_str()), 0);
      my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(display_name.c_str()));
      if (emu) {
        my_tcscpy_s(emu->floppy_disk_status[1].path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
        emu->floppy_disk_status[1].bank = 0;
        get_disk_names(full_path.c_str(), 1, emu);
        emu->d88_file[1].cur_bank = 0;
      }
      add_recent_disk(utf8_path_to_tchar(full_path.c_str()), 1);
    }
  }
}

int OSD::insert_floppy_disk(int drv, const std::string &full_path, int bank) {
  if (!vm || !emu || drv < 0 || drv >= USE_FLOPPY_DISK) return 0;

  _TCHAR path[_MAX_PATH];
  my_tcscpy_s(path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
  // get_disk_names reads any file as D88; only a D88 can hold several images
  const bool d88 = check_file_extension(path, _T(".d88")) ||
                   check_file_extension(path, _T(".d8e")) ||
                   check_file_extension(path, _T(".d77")) ||
                   check_file_extension(path, _T(".1dd"));
  int banks = d88 ? get_disk_names(full_path.c_str(), drv, emu) : 1;
  if (banks < 1) banks = 1;
  if (bank < 0 || bank >= banks) return -banks;

  vm->open_floppy_disk(drv, path, bank);
  if (!vm->is_floppy_disk_inserted(drv)) return 0;

  std::string display_name =
      path_to_utf8(utf8_to_fs_path(full_path.c_str()).filename());
  if (drv < 2) {
    my_tcscpy_s(drv == 0 ? fd1_path : fd2_path, _MAX_PATH,
                utf8_path_to_tchar(display_name.c_str()));
  }
  my_tcscpy_s(emu->floppy_disk_status[drv].path, _MAX_PATH, path);
  emu->floppy_disk_status[drv].bank = bank;
  if (d88) {
    emu->d88_file[drv].cur_bank = bank;
  } else {
    // as EMU::scan_d88_banks leaves it for a plain image
    emu->d88_file[drv].bank_num = 0;
    emu->d88_file[drv].cur_bank = -1;
  }
  add_recent_disk(path, drv);
  return banks;
}

bool OSD::load_state_file(const std::string &full_path) {
#ifdef USE_STATE
  if (!emu) return false;
  _TCHAR path[_MAX_PATH];
  my_tcscpy_s(path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
  if (!FILEIO::IsFileExisting(path)) return false;
  return emu->load_state(path);
#else
  return false;
#endif
}

void OSD::process_pending_dd() {
  if (pending_dd_path.empty()) return;

  std::string full_path = pending_dd_path;
  pending_dd_path.clear();

  if (is_tape_file(full_path)) {
    insert_tape(full_path, true);
    return;
  }
#ifdef USE_COMPACT_DISC
  if (is_cd_file(full_path)) {
    if (!vm || !vm->is_compact_disc_connected(0)) {
      open_message_box((const char*)Lang::CdDriveUnavailable);
      return;
    }
    if (insert_cd(full_path) && emu && config.reset_on_dd) {
      emu->reset();
    }
    return;
  }
#endif

  // Update last_browser_path from the selected file's directory
  fs::path selected_dir = utf8_to_fs_path(full_path.c_str()).parent_path();
  std::string dir_utf8 = path_to_utf8(selected_dir);
  my_tcscpy_s(config.last_browser_path, _MAX_PATH, utf8_path_to_tchar(dir_utf8.c_str()));

  fs::path file_p = utf8_to_fs_path(full_path.c_str());
  std::string display_name = path_to_utf8(file_p.filename());

  if (vm && emu) {
    // FD1: Always insert the first image (Bank 0)
    vm->open_floppy_disk(0, utf8_path_to_tchar(full_path.c_str()), 0);
    my_tcscpy_s(fd1_path, _MAX_PATH, utf8_path_to_tchar(display_name.c_str()));
    my_tcscpy_s(emu->floppy_disk_status[0].path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
    emu->floppy_disk_status[0].bank = 0;
    int banks = get_disk_names(full_path.c_str(), 0, emu);
    emu->d88_file[0].cur_bank = 0;
    add_recent_disk(utf8_path_to_tchar(full_path.c_str()), 0);

    // If file has a second image, insert Bank 1 to FD2 (replacing existing)
    if (banks >= 2) {
      vm->open_floppy_disk(1, utf8_path_to_tchar(full_path.c_str()), 1);
      my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(display_name.c_str()));
      my_tcscpy_s(emu->floppy_disk_status[1].path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
      emu->floppy_disk_status[1].bank = 1;
      get_disk_names(full_path.c_str(), 1, emu);
      emu->d88_file[1].cur_bank = 1;
      add_recent_disk(utf8_path_to_tchar(full_path.c_str()), 1);
    }

    if (config.reset_on_dd) {
      emu->reset();
    }
  }
}

void OSD::select_save_file(int drive, int type) {
  pending_drive = drive;
  pending_blank_type = type;
  static const SDL_DialogFileFilter filters[] = {
    { "D88 Disk Image", "d88;D88" },
  };
  std::string default_loc = tchar_path_to_utf8(config.last_browser_path);
  if (default_loc.empty()) default_loc = get_home_directory();
  native_dialog_open = true;
  SDL_ShowSaveFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      osd->pending_save_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 1, default_loc.c_str());
}

void OSD::select_tape_file(bool play) {
  pending_tape_play = play;
  static const SDL_DialogFileFilter play_filters[] = {
    { "Tape Images", "cas;CAS;cmt;CMT;n80;N80;t88;T88" },
    { "All Files", "*" },
  };
  static const SDL_DialogFileFilter rec_filters[] = {
    { "Tape Images", "cas;CAS;cmt;CMT" },
  };
  std::string default_loc = tchar_path_to_utf8(config.last_browser_path);
  if (default_loc.empty()) default_loc = get_home_directory();
  native_dialog_open = true;
  auto callback = [](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      osd->pending_tape_path = filelist[0];
    }
    osd->native_dialog_open = false;
  };
  if (play) {
    SDL_ShowOpenFileDialog(callback, this, window, play_filters, 2, default_loc.c_str(), false);
  } else {
    SDL_ShowSaveFileDialog(callback, this, window, rec_filters, 1, default_loc.c_str());
  }
}

void OSD::process_pending_tape() {
  if (pending_tape_path.empty()) return;

  std::string full_path = pending_tape_path;
  pending_tape_path.clear();

  if (!pending_tape_play) {
    // Ensure .cas/.cmt extension
    std::string ext = path_to_utf8(utf8_to_fs_path(full_path.c_str()).extension());
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext != ".cas" && ext != ".cmt") {
      full_path += ".cmt";
    }
  }
  insert_tape(full_path, pending_tape_play);
}

void OSD::insert_tape(const std::string &full_path, bool play) {
  if (!vm) return;

  // Update last_browser_path from the selected file's directory
  fs::path selected_dir = utf8_to_fs_path(full_path.c_str()).parent_path();
  std::string dir_utf8 = path_to_utf8(selected_dir);
  my_tcscpy_s(config.last_browser_path, _MAX_PATH, utf8_path_to_tchar(dir_utf8.c_str()));

  // EMU::play_tape/rec_tape are not used because out_message() opens a
  // modal message box; drive the VM directly and mirror EMU's tape status.
  _TCHAR path[_MAX_PATH];
  my_tcscpy_s(path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
  vm->close_tape(0);
  if (play) {
    vm->play_tape(0, path);
  } else {
    vm->rec_tape(0, path);
  }

  if (emu) {
    if (vm->is_tape_inserted(0)) {
      my_tcscpy_s(emu->tape_status[0].path, _MAX_PATH, path);
      emu->tape_status[0].play = play;
    } else {
      // .n80 is loaded into memory immediately, so nothing stays inserted
      emu->tape_status[0].path[0] = _T('\0');
    }
  }
  if (play) {
    add_recent_tape(path);
  }
}

void OSD::select_cd_file() {
#ifdef USE_COMPACT_DISC
  static const SDL_DialogFileFilter filters[] = {
    { "CD Images", "cue;CUE;ccd;CCD" },
    { "All Files", "*" },
  };
  std::string default_loc = tchar_path_to_utf8(config.last_browser_path);
  if (default_loc.empty()) default_loc = get_home_directory();
  native_dialog_open = true;
  SDL_ShowOpenFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      osd->pending_cd_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 2, default_loc.c_str(), false);
#endif
}

void OSD::process_pending_cd() {
  if (pending_cd_path.empty()) return;
  std::string full_path = pending_cd_path;
  pending_cd_path.clear();
  insert_cd(full_path);
}

bool OSD::insert_cd(const std::string &full_path) {
#ifdef USE_COMPACT_DISC
  if (!vm) return false;

  // Check before ejecting, so a missing or moved image keeps the current disc.
  if (!cd_image_set_exists(full_path)) {
    open_message_box((const char*)Lang::CdOpenFailed);
    return false;
  }

  fs::path selected_dir = utf8_to_fs_path(full_path.c_str()).parent_path();
  std::string dir_utf8 = path_to_utf8(selected_dir);
  my_tcscpy_s(config.last_browser_path, _MAX_PATH, utf8_path_to_tchar(dir_utf8.c_str()));

  // EMU::open_compact_disc is not used because out_message() opens a modal
  // message box; drive the VM directly and mirror EMU's CD status so that
  // restore_media() and state save/load can find the image again.
  // SCSI_CDROM::open resolves the .ccd/.cue/.img set from the base name.
  _TCHAR path[_MAX_PATH];
  my_tcscpy_s(path, _MAX_PATH, utf8_path_to_tchar(full_path.c_str()));
  vm->close_compact_disc(0);
  vm->open_compact_disc(0, path);

  if (emu) {
    if (vm->is_compact_disc_inserted(0)) {
      my_tcscpy_s(emu->compact_disc_status[0].path, _MAX_PATH, path);
    } else {
      emu->compact_disc_status[0].path[0] = _T('\0');
    }
  }
  if (!vm->is_compact_disc_inserted(0)) {
    open_message_box((const char*)Lang::CdOpenFailed);
    return false;
  }
  add_recent_cd(path);
  return true;
#else
  (void)full_path;
  return false;
#endif
}

std::string OSD::default_capture_path(const char *ext, SDL_Folder folder) {
  // Build default filename: AppName_DiskName_DateTime.ext
  std::string basename = "BubiC-8801MA";
  if (emu && emu->floppy_disk_status[0].path[0] != '\0') {
    fs::path disk_p(tchar_to_char(emu->floppy_disk_status[0].path));
    std::string stem = path_to_utf8(disk_p.stem());
    if (!stem.empty()) {
      basename += "_" + stem;
    }
  }
  // Append timestamp: YYYYMMDD_HHMMSS
  {
    time_t now = time(NULL);
    struct tm lt;
#if defined(_WIN32)
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    char ts[20];
    snprintf(ts, sizeof(ts), "%04d%02d%02d_%02d%02d%02d",
             lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
    basename += "_";
    basename += ts;
  }
  basename += ext;

  // OS ごとのユーザーフォルダ（ムービー、ミュージックなど）。取れなければホーム
  fs::path dir = fs::path(get_home_directory());
  if (folder != SDL_FOLDER_HOME) {
    if (const char *p = SDL_GetUserFolder(folder)) {
      fs::path user_dir = utf8_to_fs_path(p);
      std::error_code ec;
      if (fs::is_directory(user_dir, ec)) dir = user_dir;
    }
  }
  fs::path default_path = dir / basename;
  return path_to_utf8(default_path);
}

void OSD::show_screenshot_dialog() {
  std::string default_loc = default_capture_path(".bmp");

  static const SDL_DialogFileFilter filters[] = {
    { "BMP Image", "bmp" },
  };

  native_dialog_open = true;
  SDL_ShowSaveFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      std::lock_guard<std::mutex> lock(osd->screenshot_mutex);
      osd->pending_screenshot_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 1, default_loc.c_str());
}

void OSD::process_pending_screenshot() {
  std::string path_str;
  {
    std::lock_guard<std::mutex> lock(screenshot_mutex);
    if (pending_screenshot_path.empty()) return;
    path_str = pending_screenshot_path;
    pending_screenshot_path.clear();
  }

  // Ensure .bmp extension.
  fs::path save_p = utf8_to_fs_path(path_str.c_str());
  std::string ext = path_to_utf8(save_p.extension());
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  if (ext != ".bmp") {
    path_str += ".bmp";
  }

  // Build surface from the VM's internal screen buffer (no UI overlay).
  if (!vm_screen_buffer || vm_screen_width <= 0 || vm_screen_height <= 0) {
    OSD_LOG("Screenshot failed: no screen buffer");
    return;
  }

  SDL_Surface *surface = SDL_CreateSurfaceFrom(
      vm_screen_width, vm_screen_height, SDL_PIXELFORMAT_XRGB8888,
      vm_screen_buffer, vm_screen_width * (int)sizeof(scrntype_t));
  if (!surface) {
    OSD_LOG("Screenshot surface creation failed: %s", SDL_GetError());
    return;
  }

  if (SDL_SaveBMP(surface, path_str.c_str())) {
    OSD_LOG("Screenshot saved: %s", path_str.c_str());
  } else {
    OSD_LOG("Screenshot save failed: %s", SDL_GetError());
  }

  SDL_DestroySurface(surface);
}

void OSD::process_pending_save() {
  if (pending_save_path.empty()) return;

  std::string path_str = pending_save_path;
  pending_save_path.clear();

  // Ensure .d88 extension
  fs::path save_p = utf8_to_fs_path(path_str.c_str());
  std::string ext = path_to_utf8(save_p.extension());
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  if (ext != ".d88") {
    path_str += ".d88";
    save_p = utf8_to_fs_path(path_str.c_str());
  }

  // Update last_browser_path
  std::string dir_utf8 = path_to_utf8(save_p.parent_path());
  my_tcscpy_s(config.last_browser_path, _MAX_PATH, utf8_path_to_tchar(dir_utf8.c_str()));

  std::string filename_str = path_to_utf8(save_p.filename());

  if (emu && emu->create_blank_floppy_disk(utf8_path_to_tchar(path_str.c_str()), (uint8_t)pending_blank_type)) {
    if (vm) {
      vm->open_floppy_disk(pending_drive, utf8_path_to_tchar(path_str.c_str()), 0);
      if (pending_drive == 0) {
        my_tcscpy_s(fd1_path, _MAX_PATH, utf8_path_to_tchar(filename_str.c_str()));
      } else {
        my_tcscpy_s(fd2_path, _MAX_PATH, utf8_path_to_tchar(filename_str.c_str()));
      }

      if (emu) {
        my_tcscpy_s(emu->floppy_disk_status[pending_drive].path, _MAX_PATH, utf8_path_to_tchar(path_str.c_str()));
        emu->floppy_disk_status[pending_drive].bank = 0;
        get_disk_names(path_str.c_str(), pending_drive, emu);
        emu->d88_file[pending_drive].cur_bank = 0;
      }
      add_recent_disk(utf8_path_to_tchar(path_str.c_str()), pending_drive);
    }
  }
}

// ----------------------------------------------------------------------------
// 録音・録画（docs/dev/RecordingPlan.md）
// ----------------------------------------------------------------------------

void OSD::ensure_ffmpeg_checked() {
  if (ffmpeg_checked) return;
  ffmpeg_checked = true;
  ffmpeg_exe = find_ffmpeg(tchar_path_to_utf8(config.ffmpeg_path));
}

void OSD::start_record_sound() {
  if (now_record_sound || now_record_video || video_rec.is_finalizing() ||
      native_dialog_open) {
    return;
  }
  std::string default_loc = default_capture_path(".wav", SDL_FOLDER_MUSIC);
  static const SDL_DialogFileFilter filters[] = {
    { "WAV Audio", "wav" },
  };
  native_dialog_open = true;
  SDL_ShowSaveFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      std::lock_guard<std::mutex> lock(osd->record_mutex);
      osd->pending_record_sound_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 1, default_loc.c_str());
}

void OSD::stop_record_sound() {
  sound_rec.close();
  now_record_sound = false;
}

bool OSD::start_record_video(int fps) {
  if (now_record_video || now_record_sound || video_rec.is_finalizing() ||
      native_dialog_open) {
    return false;
  }
  if (fps > 0) record_video_fps = fps;
  std::string default_loc = default_capture_path(".mp4", SDL_FOLDER_VIDEOS);
  static const SDL_DialogFileFilter filters[] = {
    { "MP4 Video", "mp4" },
  };
  native_dialog_open = true;
  SDL_ShowSaveFileDialog([](void *userdata, const char * const *filelist, int filter) {
    OSD *osd = static_cast<OSD*>(userdata);
    if (filelist && filelist[0]) {
      std::lock_guard<std::mutex> lock(osd->record_mutex);
      osd->pending_record_video_path = filelist[0];
    }
    osd->native_dialog_open = false;
  }, this, window, filters, 1, default_loc.c_str());
  return true;
}

void OSD::stop_record_video() {
  video_rec.stop();
  now_record_video = false;
}

// 保存先に拡張子がなければ付ける
static std::string ensure_extension(const std::string &path, const char *ext) {
  fs::path p = utf8_to_fs_path(path.c_str());
  std::string cur = path_to_utf8(p.extension());
  std::transform(cur.begin(), cur.end(), cur.begin(), ::tolower);
  return cur == ext ? path : path + ext;
}

void OSD::process_pending_record() {
  std::string sound_path, video_path;
  {
    std::lock_guard<std::mutex> lock(record_mutex);
    sound_path.swap(pending_record_sound_path);
    video_path.swap(pending_record_video_path);
  }

  // 録音と録画は排他
  if (!sound_path.empty() && !now_record_sound && !now_record_video &&
      !video_rec.is_finalizing()) {
    sound_path = ensure_extension(sound_path, ".wav");
    if (sound_rec.open(sound_path, sound_rate)) {
      now_record_sound = true;
      OSD_LOG("Sound recording started: %s", sound_path.c_str());
    } else {
      open_message_box((const char *)Lang::RecordSoundFailed);
    }
  }

  if (!video_path.empty() && !now_record_video && !now_record_sound) {
    video_path = ensure_extension(video_path, ".mp4");
    ensure_ffmpeg_checked();
    video_error_shown = false;
    if (!ffmpeg_exe.empty() &&
        video_rec.start(video_path, ffmpeg_exe, vm_screen_width, vm_screen_height,
                        record_video_fps, sound_rate)) {
      now_record_video = true;
    } else {
      std::string msg = (const char *)Lang::RecordVideoFailed;
      std::string detail = ffmpeg_exe.empty() ? std::string((const char *)Lang::FfmpegNotFound)
                                              : video_rec.error_message();
      if (!detail.empty()) msg += "\n" + detail;
      video_error_shown = true;
      open_message_box(msg.c_str());
    }
  }
}

void OSD::record_audio_block(const uint16_t *buffer, int frames) {
  const int16_t *samples = reinterpret_cast<const int16_t *>(buffer);
  if (now_record_sound && !sound_rec.write(samples, frames)) {
    stop_record_sound();
    open_message_box((const char *)Lang::RecordSoundFailed);
  }
  if (now_record_video) {
    video_rec.push_audio(samples, frames);
  }
}

void OSD::record_video_frame() {
  if (!now_record_video || !vm) return;
  if (vm_screen_width != video_rec.width() || vm_screen_height != video_rec.height()) {
    stop_record_video();
    return;
  }
  video_rec.push_video_if_due(reinterpret_cast<const uint32_t *>(vm_screen_buffer),
                              vm->get_sound_buffer_ptr());
}

void OSD::update_recording_state() {
  VideoRecorder::State s = video_rec.state();
  if (now_record_video && s != VideoRecorder::State::Recording) {
    now_record_video = false;
  }
  if (s == VideoRecorder::State::Error && !video_error_shown) {
    video_error_shown = true;
    video_rec.take_failure();
    std::string msg = (const char *)Lang::RecordVideoFailed;
    std::string detail = video_rec.error_message();
    if (!detail.empty()) msg += "\n" + detail;
    open_message_box(msg.c_str());
  }
}
