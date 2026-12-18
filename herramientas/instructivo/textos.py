# -*- coding: utf-8 -*-
"""Los textos del instructivo de SKZ BINARY (castellano e inglés). Se arma con herramientas/instructivo/armar.py.
Lo que se nombra acá tiene que existir en el plugin con ese mismo nombre: si cambia un botón, cambiar acá."""

PORTADA = {
    'es': {'titulo': 'Instructivo', 'bajada': 'El bombeo que se pone y listo. Y el bajo, en fase con el bombo.',
           'nota': 'Se lee en cinco minutos. Para empezar alcanza con la página 2.'},
    'en': {'titulo': 'Manual', 'bajada': 'Pumping you drop in and forget. And the bass, in phase with the kick.',
           'nota': 'A five-minute read. Page 2 is enough to get going.'},
}

INICIO = {
    'es': {
        'titulo': 'Antes de empezar', 'sub': 'en un minuto',
        'pasos': [
            ('Ponelo en la pista que tiene que bajar', 'El bajo, un pad, un grupo entero. En Ableton Live, FL Studio o cualquier programa que abra VST3, CLAP o (en Mac) AU. Aparece como <b>SKZ MACHINES → SKZ BINARY</b>. Si no lo ves: en Ableton, Preferencias → Plug-ins → Volver a escanear; en FL Studio, Opciones → Administrar plugins → Buscar plugins.'),
            ('Dale play', 'Ya está bombeando, al tempo de tu proyecto. No hace falta el bombo ni rutear nada.'),
            ('Girá CUÁNTO BAJA', 'En −30 dB el sonido casi desaparece en cada golpe. Con −6 dB respira apenas.'),
            ('Elegí el RITMO y la FORMA', 'Con un bombo en negras va 1/4. La forma dice cómo vuelve el sonido después del golpe: probá las 16, son un clic.'),
        ],
        'a_t': 'Sencillo o Avanzado',
        'a': 'Abre siempre en <b>SENCILLO</b>: una perilla, el ritmo, las formas y FASE AUTO. En <b>AVANZADO</b> dibujás tu propia forma y tenés todo lo demás. Se cambia arriba a la derecha y no se pierde nada al ir y volver.',
        'b_t': 'También es una app',
        'b': 'Con el plugin se instala la app <b>SKZ BINARY</b>: trae un bombo y tres bajos de muestra, para probarlo sin abrir tu programa de música. Tocá TOCAR (o la barra espaciadora).',
        'indice_t': 'Qué hay en este instructivo',
    },
    'en': {
        'titulo': 'Before you start', 'sub': 'in one minute',
        'pasos': [
            ('Put it on the track that must duck', 'The bass, a pad, a whole group. In Ableton Live, FL Studio or any program that opens VST3, CLAP or (on Mac) AU. It shows up as <b>SKZ MACHINES → SKZ BINARY</b>. Not there? Ableton: Preferences → Plug-ins → Rescan; FL Studio: Options → Manage plugins → Find plugins.'),
            ('Press play', 'It is already pumping, at your project tempo. No kick and no routing needed.'),
            ('Turn HOW MUCH', 'At −30 dB the sound almost vanishes on every hit. At −6 dB it barely breathes.'),
            ('Pick the RATE and the SHAPE', 'For a four-on-the-floor kick, 1/4. The shape says how the sound comes back after the hit: try all 16, one click each.'),
        ],
        'a_t': 'Simple or Advanced',
        'a': 'It always opens in <b>SIMPLE</b>: one knob, the rate, the shapes and AUTO PHASE. In <b>ADVANCED</b> you draw your own shape and get everything else. Switch at the top right; nothing is lost going back and forth.',
        'b_t': 'It is also an app',
        'b': 'The plugin comes with the <b>SKZ BINARY</b> app: it has a kick and three demo basses, so you can try it without opening your music program. Press PLAY (or the space bar).',
        'indice_t': 'What is in this manual',
    },
}

# x, y en la ventana de 1100 × 620
SENCILLO_MARCAS = {   # cada número va al lado de lo que marca, sin tapar letras (en inglés los botones de arriba caen en otro lado)
    'es': [(36, 138), (214, 441), (1068, 134), (886, 441), (948, 81), (120, 51), (620, 56), (764, 56), (880, 56), (1050, 56)],
    'en': [(36, 138), (214, 441), (1068, 134), (886, 441), (944, 81), (120, 51), (660, 56), (795, 56), (905, 56), (1050, 56)]}
SENCILLO = {
    'es': {
        'titulo': 'La ventana', 'sub': 'dónde está cada cosa',
        'marcas': [
            '<b>CUÁNTO BAJA</b>: arrastrá para arriba o para abajo, o usá la ruedita. Con Mayús, más fino. Doble clic: −30 dB.',
            '<b>RITMO</b>: cuánto dura cada bombeo, de 1/16 a 2 compases.',
            '<b>El dibujo</b>: la línea dorada es el volumen. Abajo, en el piso, baja el sonido; arriba, pasa entero. Las barras son tu pista y la bolita es por dónde va.',
            '<b>FORMA</b>: las 16 de fábrica. Un clic y queda puesta.',
            '<b>FASE AUTO</b>: acomoda la fase del bajo con el bombo. Página 5.',
            '<b>La palabra grande</b>: qué está pasando. Con FASE AUTO dice si el bombo y el bajo SUMAN o SE RESTAN.',
            '<b>SENCILLO / AVANZADO</b>.',
            'El idioma.',
            '<b>?</b> abre este instructivo. <b>FIX</b>: contame algo que no anda o una idea. <b>ACTUALIZAR</b>: si hay una versión nueva se pone dorado.',
            'Las redes de BE SKILLZ.',
        ],
        'bloques_t': 'Con el mouse',
        'bloques': ['<b>Dejá el mouse quieto</b> sobre cualquier cosa y te dice qué es.',
                    '<b>Agrandar la ventana</b>: arrastrá la esquina de abajo a la derecha, o Ctrl + ruedita (Cmd en Mac).',
                    '<b>Clic derecho en el dibujo</b>: cuánto se mueve. En «Preciso» queda todo quieto y gasta menos.'],
    },
    'en': {
        'titulo': 'The window', 'sub': 'where everything is',
        'marcas': [
            '<b>HOW MUCH</b>: drag up or down, or use the wheel. Shift for fine moves. Double click: −30 dB.',
            '<b>RATE</b>: how long each pump lasts, from 1/16 to 2 bars.',
            '<b>The drawing</b>: the golden line is the volume. Near the floor the sound is down; at the top it goes through whole. The bars are your track and the dot shows where it is.',
            '<b>SHAPE</b>: the 16 factory ones. One click and it is on.',
            '<b>AUTO PHASE</b>: lines up the bass phase with the kick. Page 5.',
            '<b>The big word</b>: what is going on. With AUTO PHASE it says whether kick and bass ADD UP or CANCEL.',
            '<b>SIMPLE / ADVANCED</b>.',
            'The language.',
            '<b>?</b> opens this manual. <b>FIX</b>: tell me something that does not work, or an idea. <b>UPDATE</b>: it turns golden when there is a new version.',
            'BE SKILLZ links.',
        ],
        'bloques_t': 'With the mouse',
        'bloques': ['<b>Rest the mouse</b> on anything and it tells you what it is.',
                    '<b>Resize the window</b>: drag the bottom right corner, or Ctrl + wheel (Cmd on Mac).',
                    '<b>Right click on the drawing</b>: how much it moves. «Precise» keeps everything still and uses less CPU.'],
    },
}

# páginas con una foto y bloques. foto: nombre, o lista de nombres (van en fila)
PAGINAS = [
    {'id': 'formas', 'foto': 'formas',
     'es': {'titulo': 'Ritmo y formas', 'sub': 'cómo respira',
            'bloques': [
                ('Qué ritmo elegir', ['<b>1/4</b>: el de siempre para un bombo en negras.', '<b>1/8 y 1/16</b>: un temblor rápido, para pads y efectos.', '<b>1/2, 1 c y 2 c</b>: olas largas (la «c» es compás).',
                                      'En AVANZADO hay más: 1/32, 4 compases, TRESILLO y PUNTILLO.']),
                ('Qué forma elegir', ['<b>Clásica, Corta, Larga, Recta</b>: el sidechain de toda la vida, vuelve antes o después.', '<b>Seca y Golpe</b>: vuelven casi enseguida. Para que el bajo no pierda cuerpo.',
                                      '<b>Escalón y Espera</b>: el sonido queda afuera un rato y entra. Para bombos con cola larga.', '<b>Contra y Doble</b>: pegan dos veces por ciclo.',
                                      '<b>Anticipo</b>: se va antes de que llegue el golpe siguiente.', '<b>Al revés</b>: arranca arriba y se va apagando.']),
                ('Un consejo', 'Empezá con Clásica en −30 dB para escuchar bien el movimiento. Cuando te guste cómo respira, bajá la perilla hasta que apenas se note.'),
            ]},
     'en': {'titulo': 'Rate and shapes', 'sub': 'how it breathes',
            'bloques': [
                ('Which rate', ['<b>1/4</b>: the usual one for a four-on-the-floor kick.', '<b>1/8 and 1/16</b>: a fast tremble, for pads and effects.', '<b>1/2, 1 bar and 2 bars</b>: long waves.',
                                'ADVANCED has more: 1/32, 4 bars, TRIPLET and DOTTED.']),
                ('Which shape', ['<b>Classic, Short, Long, Straight</b>: the sidechain you know, coming back sooner or later.', '<b>Tight and Punch</b>: back almost at once. So the bass keeps its body.',
                                 '<b>Step and Hold</b>: the sound stays out for a while and then comes in. For kicks with a long tail.', '<b>Offbeat and Double</b>: they hit twice per cycle.',
                                 '<b>Pre-duck</b>: it leaves before the next hit arrives.', '<b>Reverse</b>: it starts on top and fades out.']),
                ('A tip', 'Start with Classic at −30 dB to hear the movement clearly. Once you like how it breathes, turn the knob down until you barely notice it.'),
            ]}},
    {'id': 'fase', 'foto': 'fase',
     'es': {'titulo': 'FASE AUTO', 'sub': 'el bombo y el bajo, para el mismo lado',
            'bloques': [
                ('Qué hace', 'El bombo y el bajo comparten los graves. Si en un golpe uno empuja para arriba y el otro para abajo, se comen entre ellos y el grave se desinfla. FASE AUTO gira la fase de los graves del bajo, golpe por golpe, para que sumen. Si no está seguro, no toca nada.'),
                ('Cómo se usa', ['Prendé <b>FASE AUTO</b> en la pista del bajo.', 'En la pista del <b>bombo</b> poné otro SKZ BINARY, prendé ahí FASE AUTO y tocá <b>ESTE ES EL BOMBO (emisor)</b>.',
                                 'Dejá el mismo <b>CANAL</b> en los dos (de fábrica, 1). Dale play y listo: no hay que rutear nada.', 'En las dos pistas, SKZ BINARY va <b>primero</b> en la cadena.']),
                ('Qué dice la palabra', ['<b class="v">SUMAN</b>: empujan juntos. Al lado, cuántos dB ganan en los graves.', '<b class="r">SE RESTAN</b>: se están comiendo.', '<b>NEUTRO</b>: ni se ayudan ni se molestan.', '<b>SIN BOMBO</b>: todavía no le llega.']),
                ('La otra manera: ENTRADA LATERAL', 'Si preferís rutear el bombo como en un sidechain común, elegí ENTRADA LATERAL y mandale el bombo por la entrada de sidechain del plugin. Usá esta si vas a congelar o exportar la pista del bajo sola.'),
            ]},
     'en': {'titulo': 'AUTO PHASE', 'sub': 'kick and bass, pushing the same way',
            'bloques': [
                ('What it does', 'Kick and bass share the lows. If on a hit one pushes up and the other pulls down, they eat each other and the low end goes flat. AUTO PHASE rotates the phase of the bass lows, hit by hit, so they add up. If it is not sure, it does not touch anything.'),
                ('How to use it', ['Turn on <b>AUTO PHASE</b> on the bass track.', 'On the <b>kick</b> track add another SKZ BINARY, turn AUTO PHASE on there and press <b>THIS IS THE KICK (sender)</b>.',
                                   'Keep the same <b>CHANNEL</b> on both (factory: 1). Press play and that is it: no routing.', 'On both tracks, SKZ BINARY goes <b>first</b> in the chain.']),
                ('What the word says', ['<b class="v">ADD UP</b>: they push together. Next to it, how many dB they gain in the lows.', '<b class="r">CANCEL</b>: they are eating each other.', '<b>NEUTRAL</b>: they neither help nor hurt.', '<b>NO KICK</b>: it is not arriving yet.']),
                ('The other way: SIDECHAIN INPUT', 'If you would rather route the kick as in a regular sidechain, pick SIDECHAIN INPUT and send it the kick through the plugin sidechain input. Use this one if you are going to freeze or export the bass track alone.'),
            ]}},
    {'id': 'emisor', 'foto': 'emisor', 'ancho': 62,
     'es': {'titulo': 'La nota del bombo', 'sub': 'en la ventana del emisor',
            'bloques': [
                ('Qué muestra', 'Cuando un SKZ BINARY está en la pista del bombo, además de mandarlo te dice <b>en qué nota está</b>. Anda también con el tema parado: alcanza con tirar el bombo.'),
                ('Cómo se lee', ['<b>La letra grande</b>: la nota donde se queda el bombo después del golpe.', '<b>Los Hz</b> y, abajo, la nota con su octava como la cuenta el Ableton Live.',
                                 '<b>La línea</b>: en el medio está la nota justa. Si la bolita está a un costado, el bombo está un poco corrido; la frase te dice cuánto moverlo (100 cents son un semitono).',
                                 '<b>Verde</b>: está justo. <b>Dorado</b>: está corrido. <b>Gris</b>: no tiene una nota clara.']),
                ('Para qué te sirve', 'Para afinar el bombo con el tema, o al menos saber qué nota conviene que haga el bajo. Si dice que es puro golpe, no te preocupes por la afinación: ese bombo no tiene.'),
                ('El cable', 'Abajo, «EL BOMBO» con los puntitos que viajan: dice si está mandando y cuántos SKZ BINARY lo escuchan. Manda solo con el tema sonando.'),
            ]},
     'en': {'titulo': "The kick's note", 'sub': 'in the sender window',
            'bloques': [
                ('What it shows', 'When a SKZ BINARY sits on the kick track, besides sending it tells you <b>which note it is</b>. It also works with the song stopped: just trigger the kick.'),
                ('How to read it', ['<b>The big letter</b>: the note the kick settles on after the hit.', '<b>The Hz</b> and, below, the note with its octave as Ableton Live counts it.',
                                    '<b>The line</b>: the exact note is in the middle. If the dot is to one side, the kick is slightly off; the sentence tells you how much to move it (100 cents are one semitone).',
                                    '<b>Green</b>: right on. <b>Golden</b>: a bit off. <b>Grey</b>: it has no clear note.']),
                ('What it is for', 'To tune the kick to your track, or at least to know which note suits the bass. If it says the kick is all punch, do not worry about tuning: that kick has no note.'),
                ('The cable', 'At the bottom, «THE KICK» with the travelling dots: it tells you whether it is sending and how many SKZ BINARYs are listening. It only sends while the song is playing.'),
            ]}},
    {'id': 'avanzado', 'foto': 'avanzado',
     'es': {'titulo': 'Avanzado', 'sub': 'dibujar tu forma',
            'bloques': [
                ('Dibujar', ['<b>Doble clic</b>: pone un punto nuevo. Doble clic en un punto: lo borra.', '<b>Arrastrar un punto</b>: lo mueve. Con Alt, sin imán.', '<b>El punto chico</b> del medio de cada tramo: lo dobla.',
                             '<b>TRAMO</b> (o clic derecho): CURVA, ESE o ESCALÓN.', '<b>IMÁN y GRILLA</b>: a qué se pegan los puntos. Al lado dice cuánto vale cada columna.', '<b>DESHACER</b> (Ctrl + Z) y <b>LIMPIAR</b>.']),
                ('Los mandos del movimiento', ['<b>FASE DEL LFO</b>: dónde arranca la forma. En 50 % queda a contratiempo.', '<b>SWING</b>: atrasa un ciclo de cada dos.', '<b>LARGO</b>: estira o aprieta la bajada sin redibujar.', '<b>SUAVE</b>: redondea los saltos.']),
                ('Elegiste una de fábrica y la querés retocar', 'Cargala con un clic y movele los puntos: pasa a decir «dibujada por vos». Queda guardada con el proyecto.'),
            ]},
     'en': {'titulo': 'Advanced', 'sub': 'draw your own shape',
            'bloques': [
                ('Drawing', ['<b>Double click</b>: adds a point. Double click on a point: deletes it.', '<b>Drag a point</b>: moves it. With Alt, no snap.', '<b>The small dot</b> in the middle of each segment: bends it.',
                             '<b>SEGMENT</b> (or right click): CURVE, S or STEP.', '<b>SNAP and GRID</b>: what the points stick to. Next to it, how much each column is worth.', '<b>UNDO</b> (Ctrl + Z) and <b>CLEAR</b>.']),
                ('The movement controls', ['<b>LFO PHASE</b>: where the shape starts. At 50 % it is on the offbeat.', '<b>SWING</b>: delays every other cycle.', '<b>LENGTH</b>: stretches or squeezes the dip without redrawing.', '<b>SMOOTH</b>: rounds the jumps.']),
                ('You picked a factory one and want to tweak it', 'Load it with one click and move its points: it will say it is drawn by you. It is saved with the project.'),
            ]}},
    {'id': 'mandos', 'foto': 'mandos', 'costado': (2, 'amano'),   # el bloque 2 (A MANO) va con su foto al lado
     'es': {'titulo': 'Lo demás de Avanzado', 'sub': 'para cuando lo necesites',
            'bloques': [
                ('BAJA', ['<b>TODO</b>: baja el sonido entero, como un sidechain común.', '<b>GRAVES</b>: baja solo lo de abajo del CORTE y lo de arriba sigue sonando.']),
                ('LO DISPARA', ['<b>TEMPO</b> (de fábrica): bombea solo, sin bombo y sin demora.', '<b>MIDI</b>: cada nota que le mandes al plugin. En Logic no llega.', '<b>BOMBO</b>: cada golpe de tu bombo, para ritmos que no van en negras.']),
                ('A MANO', ['<b>GIRO</b>: la fase de los graves, a mano. Con FASE AUTO prendida pasa a ser <b>CUÁNTO GIRA</b>.', '<b>CORRER EL BAJO</b>: unos milisegundos antes o después.', '<b>CORTE</b>: hasta dónde son «graves» (150 Hz).',
                            '<b>UMBRAL DEL BOMBO</b>: qué tan fuerte tiene que pegar para contar como golpe.', '<b>MOVIMIENTO DEL DIBUJO</b>: en 0 queda todo quieto y gasta menos. No cambia el sonido.']),
                ('PRECISIÓN o CERO LATENCIA', 'Con FASE AUTO, PRECISIÓN ve venir cada golpe y gira justo antes: la pista se demora 40 ms y tu programa lo compensa solo. Si estás tocando en vivo usá CERO LATENCIA: gira apenas lo oye.'),
            ]},
     'en': {'titulo': 'The rest of Advanced', 'sub': 'for when you need it',
            'bloques': [
                ('DUCK', ['<b>ALL</b>: ducks the whole sound, like a regular sidechain.', '<b>LOWS</b>: ducks only what is below the CROSSOVER; the rest keeps playing.']),
                ('TRIGGER', ['<b>TEMPO</b> (factory): pumps by itself, no kick and no delay.', '<b>MIDI</b>: every note you send to the plugin. It does not arrive in Logic.', '<b>KICK</b>: every hit of your kick, for rhythms that are not four-on-the-floor.']),
                ('BY HAND', ['<b>ROTATE</b>: the phase of the lows, by hand. With AUTO PHASE on it becomes <b>HOW MUCH</b> of that rotation.', '<b>SHIFT THE BASS</b>: a few milliseconds earlier or later.', '<b>CROSSOVER</b>: up to where they are «lows» (150 Hz).',
                             '<b>KICK THRESHOLD</b>: how hard it has to hit to count.', '<b>DRAWING MOTION</b>: at 0 everything stays still and uses less CPU. It does not change the sound.']),
                ('PRECISION or ZERO LATENCY', 'With AUTO PHASE, PRECISION sees each hit coming and rotates right before it: the track is delayed 40 ms and your program compensates it. If you are playing live use ZERO LATENCY: it rotates as soon as it hears the hit.'),
            ]}},
    {'id': 'ayuda', 'foto': None,
     'es': {'titulo': 'Si algo no anda', 'sub': 'lo primero que hay que mirar',
            'bloques': [
                ('No lo veo en mi programa', 'Cerralo, abrilo y hacé que vuelva a buscar plugins (página 2). Buscá SKZ BINARY, del fabricante SKZ MACHINES.'),
                ('No bombea', 'Fijate que CUÁNTO BAJA no esté en 0. En AVANZADO, que LO DISPARA esté en TEMPO: en BOMBO espera tu bombo y en MIDI espera notas.'),
                ('Bombea a destiempo', 'Elegí otro RITMO: con un bombo en negras va 1/4. En AVANZADO, FASE DEL LFO y SWING tienen que estar en 0.'),
                ('FASE AUTO dice SIN BOMBO', 'En la pista del bombo tiene que haber otro SKZ BINARY puesto como emisor, en el mismo canal, y el tema tiene que estar sonando.'),
                ('Dice que hay dos emisores en el canal', 'Dejá uno solo, o poné cada bombo en un canal distinto (hay 8).'),
                ('Exporté el bajo solo y salió sin FASE AUTO', 'El emisor necesita que las dos pistas suenen a la vez. Para exportar o congelar una sola, usá la ENTRADA LATERAL.'),
                ('La ventana se mueve trabada', 'Clic derecho en el dibujo → Preciso. Si sigue, mandame un FIX: va con los datos que necesito para verlo.'),
            ]},
     'en': {'titulo': 'If something is off', 'sub': 'what to check first',
            'bloques': [
                ('I cannot see it in my program', 'Close it, open it and have it look for plugins again (page 2). Look for SKZ BINARY, by SKZ MACHINES.'),
                ('It does not pump', 'Check that HOW MUCH is not at 0. In ADVANCED, check that TRIGGER is on TEMPO: KICK waits for your kick and MIDI waits for notes.'),
                ('It pumps off the beat', 'Pick another RATE: 1/4 for a four-on-the-floor kick. In ADVANCED, LFO PHASE and SWING must be at 0.'),
                ('AUTO PHASE says NO KICK', 'The kick track needs another SKZ BINARY set as sender, on the same channel, and the song must be playing.'),
                ('It says there are two senders on the channel', 'Keep only one, or give each kick its own channel (there are 8).'),
                ('I exported the bass alone and AUTO PHASE was gone', 'The sender needs both tracks playing at once. To export or freeze just one, use the SIDECHAIN INPUT.'),
                ('The window feels choppy', 'Right click on the drawing → Precise. If it goes on, send me a FIX: it carries the data I need to look into it.'),
            ]}},
]

FINAL = {
    'es': {'titulo': 'FIX y BE SKILLZ', 'sub': 'para que siga mejorando', 'version': 'versión',
           'bloques': [
               ('FIX', 'Si algo no anda o se te ocurre una idea, tocá FIX y escribilo. Con MANDAR me llega lo que escribas, la versión, tu sistema y una foto de la ventana; nada más, y solo cuando tocás el botón.'),
               ('ACTUALIZAR', 'SKZ BINARY se fija solo si hay una versión nueva cuando lo abrís. Si hay, el botón se pone dorado: lo tocás, ves qué trae y se instala. Con clic derecho le decís que no busque solo.'),
               ('En Mac', 'La versión de Mac está menos probada que la de Windows. Si la usás, un FIX tuyo vale doble.'),
               ('Gratis y abierto', 'Sin prueba, sin vencimiento y sin cuenta. El código es abierto (licencia AGPLv3): <span style="white-space:nowrap">github.com/Beskillz/skz-binary-plugin</span>. Lo hace SKZ MACHINES, la línea de plugins de BE SKILLZ, productor y DJ de Córdoba, Argentina.'),
           ],
           'seguime': 'Seguime: es gratis y me ayuda un montón'},
    'en': {'titulo': 'FIX and BE SKILLZ', 'sub': 'so it keeps getting better', 'version': 'version',
           'bloques': [
               ('FIX', 'If something does not work or you have an idea, press FIX and write it. SEND delivers what you write, the version, your system and a picture of the window; nothing else, and only when you press the button.'),
               ('UPDATE', 'SKZ BINARY checks for a new version when you open it. If there is one, the button turns golden: click it, see what is new and it installs. Right click to stop it from checking by itself.'),
               ('On Mac', 'The Mac version is less tested than the Windows one. If you use it, your FIX counts double.'),
               ('Free and open', 'No trial, no expiry and no account. The code is open source (AGPLv3): <span style="white-space:nowrap">github.com/Beskillz/skz-binary-plugin</span>. Made by SKZ MACHINES, the plugin line of BE SKILLZ, producer and DJ from Córdoba, Argentina.'),
           ],
           'seguime': 'Follow me: it is free and it helps me a lot'},
}
REDES = [('Instagram', '@beskillz.music', 'https://www.instagram.com/beskillz.music'), ('SoundCloud', 'soundcloud.com/beskillz', 'https://soundcloud.com/beskillz'),
         ('Spotify', 'BE SKILLZ', 'https://open.spotify.com/artist/3Nhg1M2RXA1gwTpSnS7TW2')]
