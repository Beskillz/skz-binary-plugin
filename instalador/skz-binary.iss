; ============================================================
; SKZ BINARY - instalador (Inno Setup 6)
; Pone el plugin VST3 y el CLAP en las carpetas comunes de Windows (donde los buscan Ableton Live,
; FL Studio y los demás) y la app en Archivos de programa. Por eso pide permiso de administrador.
; Se arma con armar_instalador.ps1, que le pasa la versión (archivo VERSION, una sola fuente)
; y la carpeta de lo compilado.
; ============================================================

#ifndef AppVersion
  #error "Falta /DAppVersion: armalo con instalador\armar_instalador.ps1"
#endif
#ifndef Artefactos
  #error "Falta /DArtefactos (la carpeta Release de C:\dev\skzb-build)"
#endif
; El arte (fondo, lateral, icono y los cuadros del avatar) lo arma instalador\armar_arte.py.
#ifndef Arte
  #define Arte "C:\dev\skzb-build\instalador-arte"
#endif
; El mail al que escriben con ideas: /DEmail=... (vacío: el cartel final manda a Instagram).
#ifndef Email
  #define Email ""
#endif
#define Cuadros 96
; /DPrevia arma una copia que NO instala nada (sin permiso de administrador): para mirar las pantallas.

; El AppId NO se cambia nunca: hace que una versión nueva se instale encima.
#define MyAppId   "{{000EED09-54BB-495C-A093-92035C358377}"
#define MyAppName "SKZ BINARY"
#define MyExe     "SKZ BINARY.exe"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#AppVersion}
AppVerName={#MyAppName} {#AppVersion}
AppPublisher=BE SKILLZ
AppPublisherURL=https://beskillzmusic.com/
AppCopyright=(c) 2026 Jose Manuel Castelli - BE SKILLZ
VersionInfoVersion={#AppVersion}
VersionInfoDescription=Instalador de SKZ BINARY
VersionInfoCompany=BE SKILLZ
#ifdef Previa
CreateAppDir=no
Uninstallable=no
PrivilegesRequired=lowest
#else
DefaultDirName={autopf}\SKZ BINARY
DefaultGroupName={#MyAppName}
PrivilegesRequired=admin
#endif
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=out
#ifdef Previa
OutputBaseFilename=SKZ-BINARY-previa
#else
OutputBaseFilename=SKZ-BINARY-{#AppVersion}-instalador
#endif
SetupIconFile=..\recursos\skz-binary.ico
UninstallDisplayIcon={app}\{#MyExe}
UninstallDisplayName={#MyAppName}
Compression=lzma2/max
SolidCompression=yes
; El instalador con la cara del plugin (el de SKZ COSMOS, con las dos estrellas de SKZ BINARY): oscuro, el icono y el nombre.
WizardStyle=modern dark hidebevels
DisableWelcomePage=no
WizardSizePercent=120
WizardBackColor=#07080b
WizardBackImageFile={#Arte}\fondo.png
WizardImageFile={#Arte}\lateral.bmp
WizardSmallImageFile={#Arte}\chico.bmp
CloseApplications=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Messages]
es.WelcomeLabel1=Bienvenido a [name]
es.WelcomeLabel2=Vas a instalar [name/ver]: el bombeo (sidechain) que se pone en la pista y listo, sin rutear nada. Arranca en SENCILLO: una perilla, el ritmo y 16 formas. En AVANZADO dibujás la tuya. Y FASE AUTO acomoda sola la fase del bajo con el bombo. De SKZ MACHINES, por BE SKILLZ. Es gratis.%n%nSe instalan tres cosas: el plugin VST3 (Ableton Live, FL Studio y casi todos los programas), el plugin CLAP (FL Studio, Bitwig, Reaper) y la app SKZ BINARY, que se abre sola y trae un tema de muestra para probarlo sin abrir el DAW.%n%nCerrá tu programa de música antes de seguir.
es.FinishedHeadingLabel=¡Gracias por descargar SKZ BINARY!
es.ClickFinish=

[Types]
Name: "todo"; Description: "Todo (recomendado)"
Name: "elegir"; Description: "Elegir qué instalar"; Flags: iscustom

[Components]
Name: "vst3"; Description: "Plugin VST3 (Ableton Live, FL Studio, Cubase, Studio One…)"; Types: todo elegir
Name: "clap"; Description: "Plugin CLAP (FL Studio, Bitwig, Reaper)"; Types: todo elegir
Name: "app"; Description: "App SKZ BINARY (ventana suelta, con un tema de muestra)"; Types: todo elegir

[Tasks]
Name: "escritorio"; Description: "Crear un acceso directo a la app en el escritorio"; GroupDescription: "Accesos directos:"; Components: app

[Files]
#ifndef Previa
Source: "{#Artefactos}\VST3\SKZ BINARY.vst3\*"; DestDir: "{commoncf64}\VST3\SKZ BINARY.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefactos}\CLAP\SKZ BINARY.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Artefactos}\Standalone\SKZ BINARY.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
; el instructivo en PDF, en una carpeta común: lo abren el botón «?» del plugin y el final de este instalador
Source: "{#SourcePath}\..\instructivo\SKZ-BINARY-instructivo.pdf"; DestDir: "{commonappdata}\SKZ BINARY"; Flags: ignoreversion
Source: "{#SourcePath}\..\instructivo\SKZ-BINARY-manual-en.pdf"; DestDir: "{commonappdata}\SKZ BINARY"; Flags: ignoreversion
; la licencia del código (AGPLv3) y las del código de otros: tienen que ir con cada copia
Source: "{#SourcePath}\..\LICENSE"; DestDir: "{commonappdata}\SKZ BINARY"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "{#SourcePath}\..\TERCEROS.txt"; DestDir: "{commonappdata}\SKZ BINARY"; Flags: ignoreversion
#endif
; los cuadros del avatar del final: no se instalan, se usan desde la carpeta temporal del instalador
Source: "{#Arte}\av*.bmp"; Flags: dontcopy

#ifndef Previa
[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyExe}"; Components: app
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyExe}"; Tasks: escritorio
Name: "{group}\Instructivo de SKZ BINARY"; Filename: "{commonappdata}\SKZ BINARY\SKZ-BINARY-instructivo.pdf"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\SKZ BINARY.vst3"

[Run]
Filename: "{app}\{#MyExe}"; Description: "Abrir la app SKZ BINARY"; Components: app; Flags: nowait postinstall skipifsilent
#endif

[Code]
// ── Lo propio de este instalador ──
// 1) Después de la bienvenida, una página pide seguir a BE SKILLZ en Instagram y SoundCloud. Cada botón abre la página y
//    recién a los 3 segundos queda tildado; «Siguiente» se prende con los dos tildados. No se puede comprobar que de verdad
//    lo siguieron: eso solo lo sabe Instagram. La primera vez queda anotado y las actualizaciones no lo vuelven a pedir; tampoco
//    si ya lo siguió instalando otro plugin de SKZ MACHINES (SKZ COSMOS anota lo mismo en su clave).
//    Instalando en silencio (el botón Actualizar del plugin) la página no aparece.
// 2) Al final, el avatar de BE SKILLZ baila (96 cuadros, 12 por segundo) mientras se escribe su mensaje. Cada cuadro se
//    dibuja directo sobre un recuadro propio, encima del anterior: cambiar la imagen del control la borraba antes y parpadeaba.
//    El recuadro además se pinta solo cuando Windows se lo pide (ProcEscena): nunca queda vacío ni gris.
//    El mensaje va igual (15/12): cambiarle el Caption al cartel 12 veces por
//    segundo lo borraba entero cada vez. Ahora se arma en una hoja aparte (el fondo limpio + las letras) y pasa de una sola vez.
// 3) Al tocar «Finalizar» después de instalar, se abren el SoundCloud de BE SKILLZ y el instructivo (no en silencio).
const
  URL_IG = 'https://www.instagram.com/beskillz.music';
  URL_SC = 'https://soundcloud.com/beskillz';
  URL_SP = 'https://open.spotify.com/artist/3Nhg1M2RXA1gwTpSnS7TW2';
  CUADROS = {#Cuadros};
  CLAVE = 'Software\SKZ MACHINES\SKZ BINARY';
  CLAVE_TODOS = 'Software\SKZ MACHINES';
  CLAVE_COSMOS = 'Software\SKZ MACHINES\SKZ COSMOS';
  EMAIL = '{#Email}';
  ESPERA = 36;   // 3 segundos, en tics de 83 ms
var
  PagSeguir: TWizardPage;
  BIg, BSc, BSp: TNewButton;
  LFalta: TNewStaticText;
  SiguioIg, SiguioSc, AvatarListo, FinalListo: Boolean;
  EspIg, EspSc, Cuadro, Letras: Integer;
  Reloj: LongWord;
  Mensaje: String;
  Marco: TBitmap;
  Escena: TPanel;   // recuadro propio del avatar: es otra ventana, así que la página no lo borra cuando se repinta
  Fallas: Integer;
  ProcVieja: Longint;   // el que pintaba el recuadro antes de que lo pinte ProcEscena
  MarcoListo: Boolean;
  Papel: TPanel;            // recuadro propio del mensaje
  Limpia, Hoja: TBitmap;    // el fondo de ese pedazo de la ventana, y el fondo con las letras
  Renglones: array of String;
  AltoRenglon: Integer;
  VPapel, PapelViejo: Longint;
  HojaLista, PapelFallo: Boolean;

function SetTimer(hWnd, nIDEvent, uElapse, lpTimerFunc: LongWord): LongWord; external 'SetTimer@user32.dll stdcall';
function KillTimer(hWnd, nIDEvent: LongWord): LongWord; external 'KillTimer@user32.dll stdcall';
function GetDC(h: HWND): LongWord; external 'GetDC@user32.dll stdcall';
function ReleaseDC(h: HWND; dc: LongWord): Integer; external 'ReleaseDC@user32.dll stdcall';
function SetStretchBltMode(dc: LongWord; modo: Integer): Integer; external 'SetStretchBltMode@gdi32.dll stdcall';
function SetWindowLong(h: HWND; indice: Integer; valor: Longint): Longint; external 'SetWindowLongW@user32.dll stdcall';
function CallWindowProc(proc: Longint; h: HWND; msg: LongWord; wp, lp: Longint): Longint; external 'CallWindowProcW@user32.dll stdcall';
function ValidateRect(h: HWND; rect: Longint): Integer; external 'ValidateRect@user32.dll stdcall';
function IsIconic(h: HWND): Integer; external 'IsIconic@user32.dll stdcall';
function BitBlt(dst: LongWord; x, y, w, h: Integer; src: LongWord; sx, sy: Integer; rop: LongWord): Integer; external 'BitBlt@gdi32.dll stdcall';
function StretchBlt(dst: LongWord; x, y, w, h: Integer; src: LongWord; sx, sy, sw, sh: Integer; rop: LongWord): Integer; external 'StretchBlt@gdi32.dll stdcall';

procedure Poner(b: TNewButton; Texto: String);
begin
  if b.Caption <> Texto then b.Caption := Texto;
end;

procedure VerSiguiente;
var t: String;
begin
  if WizardForm.CurPageID <> PagSeguir.ID then exit;
  WizardForm.NextButton.Enabled := SiguioIg and SiguioSc;
  if SiguioIg and SiguioSc then t := '¡Gracias! Ya podés tocar «Siguiente».'
  else if (EspIg > 0) or (EspSc > 0) then t := 'Tocá «Seguir» en la página que se abrió y volvé.'
  else if SiguioIg then t := 'Falta uno: SoundCloud.'
  else if SiguioSc then t := 'Falta uno: Instagram.'
  else t := '«Siguiente» se prende cuando seguiste en los dos.';
  if LFalta.Caption <> t then LFalta.Caption := t;
end;

procedure Abrir(Url: String);
var e: Integer;
begin
  if GetEnv('SKZ_PRUEBA') <> '1' then ShellExec('open', Url, '', '', SW_SHOWNORMAL, ewNoWait, e);   // SKZ_PRUEBA=1: las fotos de prueba no abren el navegador
end;

procedure ClicRed(Sender: TObject);
begin
  if Sender = BIg then begin Abrir(URL_IG); if not SiguioIg then begin EspIg := ESPERA; BIg.Enabled := False; end; end
  else if Sender = BSc then begin Abrir(URL_SC); if not SiguioSc then begin EspSc := ESPERA; BSc.Enabled := False; end; end
  else begin Abrir(URL_SP); BSp.Caption := '✔   Spotify   ·   BE SKILLZ'; end;
  VerSiguiente;
end;

function Boton(Texto: String; Arriba: Integer): TNewButton;
begin
  Result := TNewButton.Create(PagSeguir);
  Result.Parent := PagSeguir.Surface;
  Result.SetBounds(0, Arriba, PagSeguir.SurfaceWidth, ScaleY(40));
  Result.Caption := Texto;
  Result.Font.Size := 11;
  Result.OnClick := @ClicRed;
end;

procedure Pintar(dc: LongWord);
begin
  if (dc = 0) or not MarcoListo then exit;
  SetStretchBltMode(dc, 4);
  StretchBlt(dc, 0, 0, Escena.Width, Escena.Height, Marco.Canvas.Handle, 0, 0, Marco.Width, Marco.Height, $00CC0020);
end;

procedure Dibujar;
var dc: LongWord;
begin
  Marco.LoadFromFile(ExpandConstant('{tmp}\av') + Format('%.3d', [Cuadro]) + '.bmp');
  MarcoListo := True;
  dc := GetDC(Escena.Handle);
  if dc <> 0 then
  begin
    Pintar(dc);
    ReleaseDC(Escena.Handle, dc);
  end;
end;

// El recuadro del avatar se pinta solo: cuando Windows pide borrarlo no se borra, y cuando pide pintarlo va el cuadro
// que toca. Así no hay ningún momento en que se vea vacío (era el «flash»).
function ProcEscena(h: HWND; msg: LongWord; wp, lp: Longint): Longint;
var dc: LongWord;
begin
  if MarcoListo and (msg = 20) then Result := 1                      // WM_ERASEBKGND
  else if MarcoListo and (msg = 15) then                              // WM_PAINT
  begin
    ValidateRect(h, 0);
    dc := GetDC(h);
    if dc <> 0 then begin Pintar(dc); ReleaseDC(h, dc); end;
    Result := 0;
  end
  else if MarcoListo and (msg = $318) then begin Pintar(wp); Result := 0; end   // WM_PRINTCLIENT
  else if ProcVieja <> 0 then Result := CallWindowProc(ProcVieja, h, msg, wp, lp)
  else Result := 0;
end;

// ── el mensaje que se escribe solo ──
procedure PasarHoja(dc: LongWord);
begin
  if (dc <> 0) and HojaLista then BitBlt(dc, 0, 0, Hoja.Width, Hoja.Height, Hoja.Canvas.Handle, 0, 0, $00CC0020);
end;

function ProcPapel(h: HWND; msg: LongWord; wp, lp: Longint): Longint;
var dc: LongWord;
begin
  if HojaLista and (msg = 20) then Result := 1                       // WM_ERASEBKGND: no se borra nunca
  else if HojaLista and (msg = 15) then                               // WM_PAINT
  begin
    ValidateRect(h, 0);
    dc := GetDC(h);
    if dc <> 0 then begin PasarHoja(dc); ReleaseDC(h, dc); end;
    Result := 0;
  end
  else if HojaLista and (msg = $318) then begin PasarHoja(wp); Result := 0; end   // WM_PRINTCLIENT
  else if PapelViejo <> 0 then Result := CallWindowProc(PapelViejo, h, msg, wp, lp)
  else Result := 0;
end;

procedure SumarRenglon(s: String);
begin
  SetArrayLength(Renglones, GetArrayLength(Renglones) + 1);
  Renglones[GetArrayLength(Renglones) - 1] := s;
end;

// Corta el mensaje en renglones de antemano: así una palabra a medio escribir no salta de línea.
procedure Cortar(Ancho: Integer);
var i: Integer; palabra, r: String; c: Char;
begin
  SetArrayLength(Renglones, 0);
  r := ''; palabra := '';
  for i := 1 to Length(Mensaje) + 1 do
  begin
    if i <= Length(Mensaje) then c := Mensaje[i] else c := #13;
    if c = #10 then continue;
    if (c = ' ') or (c = #13) then
    begin
      if r = '' then r := palabra
      else if Hoja.Canvas.TextWidth(r + ' ' + palabra) <= Ancho then r := r + ' ' + palabra
      else begin SumarRenglon(r); r := palabra; end;
      palabra := '';
      if c = #13 then begin SumarRenglon(r); r := ''; end;
    end
    else palabra := palabra + c;
  end;
end;

procedure Escribir(Hasta: Integer);
var i, quedan: Integer; s: String; dc: LongWord;
begin
  BitBlt(Hoja.Canvas.Handle, 0, 0, Hoja.Width, Hoja.Height, Limpia.Canvas.Handle, 0, 0, $00CC0020);
  Hoja.Canvas.Brush.Style := bsClear;
  quedan := Hasta;
  for i := 0 to GetArrayLength(Renglones) - 1 do
  begin
    if quedan <= 0 then break;
    s := Copy(Renglones[i], 1, quedan);
    if s <> '' then Hoja.Canvas.TextOut(0, i * AltoRenglon, s);
    quedan := quedan - Length(Renglones[i]) - 1;
  end;
  dc := GetDC(VPapel);
  if dc <> 0 then begin PasarHoja(dc); ReleaseDC(VPapel, dc); end;
end;

// Se arma en un tic de la página final, con la ventana ya pintada: de ahí se copia el fondo limpio (la página misma, no la
// pantalla: sale bien aunque haya otra ventana encima). Minimizada, espera.
procedure ArmarPapel;
var dc: LongWord; L: TNewStaticText;
begin
  if IsIconic(WizardForm.Handle) <> 0 then exit;
  L := WizardForm.FinishedLabel;
  Limpia := TBitmap.Create; Limpia.Width := L.Width; Limpia.Height := L.Height;
  Hoja := TBitmap.Create; Hoja.Width := L.Width; Hoja.Height := L.Height;
  dc := GetDC(WizardForm.FinishedPage.Handle);
  if dc = 0 then RaiseException('GetDC');
  BitBlt(Limpia.Canvas.Handle, 0, 0, L.Width, L.Height, dc, L.Left, L.Top, $00CC0020);
  ReleaseDC(WizardForm.FinishedPage.Handle, dc);
  Hoja.Canvas.Font.Name := L.Font.Name;
  Hoja.Canvas.Font.Height := L.Font.Height;
  Hoja.Canvas.Font.Color := $F4F1EF;
  AltoRenglon := Hoja.Canvas.TextHeight('Ág');
  Cortar(L.Width);
  BitBlt(Hoja.Canvas.Handle, 0, 0, Hoja.Width, Hoja.Height, Limpia.Canvas.Handle, 0, 0, $00CC0020);
  Papel := TPanel.Create(WizardForm);
  Papel.Parent := WizardForm.FinishedPage;
  Papel.BevelOuter := bvNone;
  Papel.ParentBackground := False;
  Papel.Color := $0B0807;
  Papel.SetBounds(-L.Width - 50, L.Top, L.Width, L.Height);   // nace afuera de la vista; entra cuando ya se pinta solo
  VPapel := Papel.Handle;
  HojaLista := True;
  PapelViejo := SetWindowLong(VPapel, -4, CreateCallback(@ProcPapel));
  Papel.SetBounds(L.Left, L.Top, L.Width, L.Height);
end;

// Antes de cerrar, el recuadro vuelve a su pintor de siempre: el nuestro vive en el código del instalador, que se descarga.
procedure SoltarEscena;
begin
  if PapelViejo <> 0 then
  begin
    try
      SetWindowLong(VPapel, -4, PapelViejo);
    except
    end;
    PapelViejo := 0;
  end;
  HojaLista := False;
  MarcoListo := False;
  if ProcVieja <> 0 then
  begin
    try
      SetWindowLong(Escena.Handle, -4, ProcVieja);
    except
    end;
    ProcVieja := 0;
    AvatarListo := False;
  end;
end;

procedure Tic(h, msg, id, t: LongWord);
begin
  try
    if WizardForm.CurPageID = PagSeguir.ID then
    begin
      if EspIg > 0 then
      begin
        EspIg := EspIg - 1;
        if EspIg = 0 then begin SiguioIg := True; BIg.Enabled := True; Poner(BIg, '✔   Instagram   ·   @beskillz.music'); end
        else Poner(BIg, 'Se abrió Instagram: tocá «Seguir» ahí   ·   ' + IntToStr((EspIg + 11) div 12));
      end;
      if EspSc > 0 then
      begin
        EspSc := EspSc - 1;
        if EspSc = 0 then begin SiguioSc := True; BSc.Enabled := True; Poner(BSc, '✔   SoundCloud   ·   beskillz'); end
        else Poner(BSc, 'Se abrió SoundCloud: tocá «Seguir» ahí   ·   ' + IntToStr((EspSc + 11) div 12));
      end;
      VerSiguiente;
    end;
    if (WizardForm.CurPageID = wpFinished) and FinalListo then
    begin
      if AvatarListo then
      begin
        Dibujar;
        Cuadro := (Cuadro + 1) mod CUADROS;
      end;
      if not HojaLista and not PapelFallo then
      begin
        try
          ArmarPapel;
        except
          // si algo falla, el mensaje entero en el cartel de siempre (sin escribirse solo: es lo que parpadeaba)
          Log('texto: ' + GetExceptionMessage);
          PapelFallo := True; HojaLista := False;
          WizardForm.FinishedLabel.Caption := Mensaje;
          WizardForm.FinishedLabel.Visible := True;
        end;
      end
      else if HojaLista and (Letras < Length(Mensaje)) then
      begin
        Letras := Letras + 3;
        Escribir(Letras);
      end;
    end;
  except
    Fallas := Fallas + 1;
    if Fallas < 6 then Log('tic: ' + GetExceptionMessage);
  end;
end;

procedure InitializeWizard;
var t: TNewStaticText;
begin
  PagSeguir := CreateCustomPage(wpWelcome, 'Antes de instalar: seguime', 'SKZ BINARY es gratis. Lo único que te pido a cambio es esto.');
  t := TNewStaticText.Create(PagSeguir);
  t.Parent := PagSeguir.Surface; t.AutoSize := False; t.WordWrap := True;
  t.SetBounds(0, 0, PagSeguir.SurfaceWidth, ScaleY(56));
  t.Font.Size := 10;
  t.Caption := 'Hago estos plugins para que producir sea cada día más cómodo, y los regalo. Seguime en Instagram y en SoundCloud: es gratis, tarda diez segundos y a mí me ayuda un montón.';
  BIg := Boton('1   ·   Seguir en Instagram   ·   @beskillz.music', ScaleY(68));
  BSc := Boton('2   ·   Seguir en SoundCloud   ·   beskillz', ScaleY(116));
  BSp := Boton('Y si querés, también en Spotify', ScaleY(176));
  BSp.Height := ScaleY(30); BSp.Font.Size := 9;
  LFalta := TNewStaticText.Create(PagSeguir);
  LFalta.Parent := PagSeguir.Surface; LFalta.AutoSize := False;
  LFalta.SetBounds(0, ScaleY(218), PagSeguir.SurfaceWidth, ScaleY(20));
  LFalta.Font.Size := 10; LFalta.Font.Style := [fsBold];
  Marco := TBitmap.Create;
  if not WizardSilent then Reloj := SetTimer(0, 0, 83, CreateCallback(@Tic));
end;

function YaSiguio: Boolean;
begin
  Result := RegValueExists(HKCU, CLAVE, 'Siguio') or RegValueExists(HKCU, CLAVE_TODOS, 'Siguio') or RegValueExists(HKCU, CLAVE_COSMOS, 'Siguio');
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = PagSeguir.ID) and (WizardSilent or (YaSiguio and (GetEnv('SKZ_PRUEBA') <> '1')));
  if PageID = PagSeguir.ID then Log('seguir: saltar=' + IntToStr(Ord(Result)) + ' prueba=[' + GetEnv('SKZ_PRUEBA') + ']');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = PagSeguir.ID) and not WizardSilent and not (SiguioIg and SiguioSc) then
  begin
    MsgBox('Primero seguime en los dos: Instagram y SoundCloud.', mbInformation, MB_OK);
    Result := False;
  end;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  VerSiguiente;
  if (CurPageID = wpFinished) and not FinalListo and not WizardSilent then
  begin
    Mensaje := 'Soy BE SKILLZ. Día a día trabajo para ayudarte a que producir sea cada vez mejor y más cómodo.' + #13#10 + #13#10 + '¿Tenés una idea para este plugin o para uno nuevo? ';
    if EMAIL <> '' then Mensaje := Mensaje + 'Escribime a ' + EMAIL + ': seguro la podemos hacer realidad.'
    else Mensaje := Mensaje + 'Escribime por Instagram (@beskillz.music): seguro la podemos hacer realidad.';
    Mensaje := Mensaje + #13#10 + #13#10 + 'Abrí tu programa de música y buscá SKZ BINARY, de SKZ MACHINES.';
    WizardForm.FinishedLabel.AutoSize := False;
    WizardForm.FinishedLabel.Height := ScaleY(150);
    WizardForm.FinishedLabel.Font.Size := 10;
    WizardForm.FinishedLabel.Caption := '';
    WizardForm.FinishedLabel.Visible := False;   // el mensaje lo escribe Papel
    WizardForm.RunList.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height + ScaleY(6);
    try
      ExtractTemporaryFiles('{tmp}\av*.bmp');
      // el control queda con el primer cuadro: si Windows repinta la página, se ve al avatar y no el cartel de la bienvenida
      WizardForm.WizardBitmapImage2.Bitmap.LoadFromFile(ExpandConstant('{tmp}\av000.bmp'));
      Escena := TPanel.Create(WizardForm);
      Escena.Parent := WizardForm.FinishedPage;
      Escena.BevelOuter := bvNone;
      Escena.ParentBackground := False;
      Escena.Color := $0B0807;
      Escena.Caption := '';
      Escena.SetBounds(WizardForm.WizardBitmapImage2.Left, WizardForm.WizardBitmapImage2.Top, WizardForm.WizardBitmapImage2.Width, WizardForm.WizardBitmapImage2.Height);
      Cuadro := 0;
      Dibujar;
      ProcVieja := SetWindowLong(Escena.Handle, -4, CreateCallback(@ProcEscena));
      AvatarListo := True;
    except
      Log('avatar: ' + GetExceptionMessage);
    end;
    FinalListo := True;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    if SiguioIg and SiguioSc and (GetEnv('SKZ_PRUEBA') <> '1') then
    begin
      RegWriteStringValue(HKCU, CLAVE, 'Siguio', '1');
      RegWriteStringValue(HKCU, CLAVE_TODOS, 'Siguio', '1');   // vale para los demás plugins de SKZ MACHINES
    end;
  // al tocar «Finalizar»: se abre el SoundCloud de BE SKILLZ. No en silencio: el botón Actualizar no abre nada.
  if CurStep = ssDone then SoltarEscena;
  if (CurStep = ssDone) and not WizardSilent then
  begin
    Log('final: abre SoundCloud');
    Abrir(URL_SC);
    if FileExists(ExpandConstant('{commonappdata}\SKZ BINARY\SKZ-BINARY-instructivo.pdf')) then
      Abrir(ExpandConstant('{commonappdata}\SKZ BINARY\SKZ-BINARY-instructivo.pdf'));   // queda adelante del navegador, como en SKZ COSMOS
  end;
end;

procedure DeinitializeSetup;
begin
  if Reloj <> 0 then KillTimer(0, Reloj);
  SoltarEscena;
end;
