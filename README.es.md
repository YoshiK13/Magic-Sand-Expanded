# Magic Sand

[![Licencia: GPL v2](https://img.shields.io/badge/Licencia-GPL_v2-blue.svg)](COPYING)
[![openFrameworks 0.12.1](https://img.shields.io/badge/openFrameworks-0.12.1-brightgreen.svg)](https://openframeworks.cc/)
[![Plataforma](https://img.shields.io/badge/Plataforma-Linux%20%7C%20Windows%20%7C%20macOS-orange.svg)](#instrucciones-por-sistema-operativo)

> **Language / Idioma:** [English Version (README.md)](README.md) | **Español**

---

**Magic Sand** es un software de código abierto para operar areneros de realidad aumentada (AR Sandbox) interactivos:

![Primera vista del arenero Magic Sandbox](./art/general-view-2.jpg)

Un arenero de realidad aumentada está compuesto por una caja de arena física, un sensor de profundidad (como el sensor Kinect) y un proyector de video emparejados. El software provisto en este repositorio controla el proyector y el sensor Kinect para proyectar sobre la arena curvas de nivel topográficas y colores dinámicos en tiempo real, calculados según la altura medida de la arena.

Este proyecto fue inspirado y adaptado del proyecto pionero [Augmented Reality Sandbox](https://arsandbox.ucdavis.edu) desarrollado por [UC Davis](http://idav.ucdavis.edu/~okreylos/ResDev/SARndbox/). Es una adaptación parcial del software [SARndbox](https://github.com/KeckCAVES/SARndbox) de Oliver Kreylos bajo [openframeworks](http://openframeworks.cc/) y utiliza algoritmos de calibración derivados de [ofxKinectProjectorToolkit](https://github.com/genekogan/ofxKinectProjectorToolkit) por Gene Kogan.

Fue portado a openFrameworks con compatibilidad multiplataforma (Linux / macOS / Windows), una interfaz gráfica sencilla y un procedimiento de calibración robusto por [Thomas Wolf](https://thomwolf.io), y posteriormente ampliado con juegos educativos interactivos por [Rasmus R. Paulsen](http://people.compute.dtu.dk/rapa).

![Animación de Magic Sandbox](./art/animated-box.gif)

Magic Sand fue desarrollado con el objetivo primordial de facilitar el uso de un arenero de realidad aumentada en entornos domésticos, educativos y familiares:
- Funcionar en portátiles y computadoras de gama media (Windows / macOS / Linux, requisitos mínimos de GPU).
- Calibración rápida y sencilla para montar, desmontar y transportar el arenero con facilidad.
- Interfaz gráfica accesible e intuitiva.
- Arquitectura extensible para el desarrollo de nuevos juegos y aplicaciones sobre la arena.

![Vista de Magic Sandbox](./art/general-view.jpg)

---

## Características Principales

Funciona en una computadora conectada a un proyector convencional y un sensor Kinect. El software proyecta gradientes de color continuos e isolíneas en función de la altura del relieve medido por la Kinect, transformando cualquier caja de arena en un entorno interactivo y visualmente atractivo.

![Vista de la interfaz de control](./art/explication.png)

---

## Montaje Físico y Requisitos de Hardware

1. **Guía de Montaje:**
   La manera más directa de armar la estructura física se encuentra descrita paso a paso en el [tutorial de montaje](https://imgur.com/gallery/Q86wR) y en el [hilo de Reddit DIY](https://www.reddit.com/r/DIY/comments/4v1gfi/a_magic_sandbox_i_made_for_my_3_yo_sons_birthday/).

2. **Componentes Necesarios:**
   - **Sensor Kinect:** Xbox 360 Kinect (Modelo 1414) o Kinect for Windows v1 (Modelo 1473).
   - **Fuente de Alimentación de 12V dedicada:** El sensor Kinect requiere estar enchufado a la toma de corriente eléctrica de la pared (la energía del cable USB es insuficiente para alimentar el láser infrarrojo y los motores).
   - **Proyector de Video:** Orientado cenitalmente hacia abajo, apuntando directamente sobre la superficie del arenero.
   - **Caja de Arena:** Con arena fina blanca o clara para una reflexión cromática óptima.
   - **Puerto USB 2.0:** Conectar el sensor a un puerto nativo **USB 2.0 (color negro)** o mediante un HUB USB 2.0 (evita controladores USB 3.0/3.1 conflictivos que puedan causar microcortes en el flujo de profundidad).

---

## Instrucciones por Sistema Operativo

### Windows (Windows 10 / Windows 11, x64)

#### Requisitos Previos e Instalación de Controladores:
1. **Actualizar Controladores de Video:** Asegúrate de tener actualizados los controladores de tu tarjeta gráfica.
2. **Instalar Componentes Visual C++ Runtime:**
   - Descarga e instala los componentes [Visual C++ Redistributable 2015–2022](https://learn.microsoft.com/es-es/cpp/windows/latest-supported-vc-redist) (**x64**).
   - **Importante:** Instala el componente **x64** correspondiente a la compilación de 64 bits con Visual Studio 2022 (`v143`) y openFrameworks 0.12.1.
3. **Instalar Controladores USB con Zadig:**
   - Descarga la herramienta gratuita de controladores USB [Zadig](http://zadig.akeo.ie/).
   - Conecta el sensor Kinect y ejecuta Zadig.
   - En el menú desplegable de dispositivos, localiza **Xbox Camera**, **Xbox Motor** y **Xbox Audio**.
   - Para cada uno de estos subdispositivos, selecciona el controlador **libusb-win32 (v1.2.6.0)** mediante las flechas de selección y presiona **Install Driver** (o **Replace Driver**).
   - Es necesario repetir esta operación para cada uno de los subdispositivos: una vez para la cámara, una vez para el motor y una vez para el audio.
   - Para más detalles, consulta la [guía de libfreenect para Windows](https://github.com/OpenKinect/libfreenect#windows) y la [documentación de ofxKinect para Windows](https://github.com/openframeworks/openFrameworks/tree/master/addons/ofxKinect#windows).
4. **Solución a Problemas de Detección:**
   - Si la Kinect no es detectada tras ejecutar Zadig, instala el paquete [Microsoft Kinect for Windows SDK 1.0](https://www.microsoft.com/en-us/download/details.aspx?id=28782) (o SDK 1.8), reinicia el equipo y ejecuta nuevamente Zadig asegurando que `libusb-win32` quede asignado a los dispositivos de la Kinect.
   - En equipos con Windows 10 y Windows 11 sobre puertos USB 3.0, en ocasiones puede ser necesario desconectar y volver a conectar el cable USB del sensor una o dos veces tras iniciar la aplicación hasta que la imagen de profundidad se sincronice.

#### Compilación desde Código Fuente:
1. Instala **openFrameworks 0.12.1** para Visual Studio y clona los commits fijados de los addons requeridos en `OF_ROOT/addons/`: `ofxCv` (`209a3986`), `ofxParagraph` (`41dbfd2e`), `ofxDatGui` (`0c2230af`) y `ofxModal` (`71bfaa28`).
2. Ejecuta el script de parches PowerShell (`patches/patch_addons_of012.ps1`) para aplicar las correcciones de C++20, OpenCV 4 y Kinect K4W en `OF_ROOT/addons/`.
3. Ejecuta **Project Generator -> Update de openFrameworks 0.12.1** sobre esta carpeta (necesario para enlazar los binarios de OpenCV 4 como `opencv_world4*.lib`), y luego abre [Magic-Sand.sln](Magic-Sand.sln) con **Visual Studio 2022** (plataforma **x64**, toolset `v143`, **C++20**; `Win32` no está soportado en openFrameworks 0.12.1).

*Nota sobre Persistencia de Datos:* Si Magic Sand se instala en una ruta de solo lectura (como `Archivos de Programa` / `Program Files`), los archivos de calibración y ajustes mutables se redirigen automáticamente a `%APPDATA%\Magic-Sand\data\`.

---

### macOS (macOS 10.15+)

#### Inicio Rápido:
1. Descarga el paquete precompilado de Magic Sand para macOS y extráelo en cualquier carpeta de tu equipo.
2. Conecta el sensor Kinect (con su adaptador de 12V a la pared) y el proyector.
3. Ejecuta la aplicación `Magic-Sand.app`.

*Nota sobre Persistencia de Datos:* Si el directorio `data/` dentro del paquete `.app` es de solo lectura (por ejemplo en `/Applications` o bajo App Translocation), los ajustes y calibraciones mutables se almacenan automáticamente en `~/Library/Application Support/Magic-Sand/data/`.

#### Compilación desde Código Fuente:
- Clona los addons fijados (`ofxCv` `209a3986`, `ofxParagraph` `41dbfd2e`, `ofxDatGui` `0c2230af`, `ofxModal` `71bfaa28`), ejecuta `patches/patch_addons_of012.sh <OF_ROOT>/addons` y ejecuta **Project Generator -> Update de openFrameworks 0.12.1** sobre [Magic-Sand.xcodeproj](Magic-Sand.xcodeproj) (para enlazar los binarios de OpenCV 4 y `libusb-1.0` junto con los metadatos actualizados de macOS `10.15+` y **C++20**).
- Autoriza los permisos de cámara cuando se soliciten en **Ajustes del Sistema > Privacidad y Seguridad > Cámara** (`NSCameraUsageDescription` incluido en `openFrameworks-Info.plist`).

---

### Linux

El repositorio actual incorpora un empaquetado moderno en **AppImage** (`./build_linux.sh`) basado en **openFrameworks 0.12.1 (GLFW 3.3 + OpenGL 3.2 Core y respaldo GL2)** con renderizado en dos ventanas, configuración automática de permisos USB/`udev` y almacenamiento persistente de datos.

#### Requisitos Previos:
- **glibc >= 2.35** (Ubuntu 22.04+, Debian 12+, Fedora 36+, Arch Linux o derivados).
- Paquete **`libusb-1.0-0`** instalado en el anfitrión (`sudo apt install libusb-1.0-0`).
- **`libfuse2`** para ejecutar la AppImage directamente, o ejecutarla con `--appimage-extract-and-run` en sistemas sin FUSE.
- **`libgomp1`** (Debian/Ubuntu) o **`gcc-libs`** (Arch) para el runtime OpenMP del anfitrión (purgado del AppImage para evitar conflictos con GCC/Mesa del sistema).

#### 1. Ejecución con AppImage Portátil:
```bash
chmod +x Magic-Sand-x86_64.AppImage
./Magic-Sand-x86_64.AppImage
```

Opciones del lanzador:
- `--gpu=auto|nvidia|mesa|software`: Selecciona el proveedor OpenGL/GLX o rasterizador por software.
- `--gl2`: Fuerza el renderizado de compatibilidad OpenGL 2.1 en lugar de GL 3.2 Core.
- `--wayland`: Permite usar Wayland nativo en lugar de XWayland/X11 (por defecto X11/XWayland para posicionamiento fiable multimonitor).
- `--setup` / `--setup-kinect`: Instala/actualiza reglas `udev` de Kinect, blacklist del kernel y búfer USB de 128 MB.
- `--uninstall` / `--uninstall-kinect`: Elimina las reglas `udev` de Kinect y la configuración del búfer USB.
- `--diagnostics`: Muestra información de GPU, sesión gráfica, estado USB/Kinect del kernel (`usbfs_memory_mb`, `gspca_kinect`, `power/control`, `lsusb`) y enlaces `ldd`, y luego sale.

#### 2. Configuración del Sensor Kinect, Blacklist y Búfer USB:
Kinect v1 (Xbox 360 Modelo 1414 y K4W Modelo 1473) requiere reglas `udev`, bloqueo del módulo conflictivo `gspca_kinect`, desactivación de autosuspensión USB en el hub padre y ampliación de `usbfs_memory_mb` a **128 MB** para evitar pérdida de fotogramas isócronos:
```bash
# Configuración automática a través del parámetro de la AppImage:
./Magic-Sand-x86_64.AppImage --setup-kinect

# O ejecutando directamente el script incluido con permisos de administrador:
sudo ./setup_kinect_linux.sh
```
*Si deseas desinstalar estas configuraciones en cualquier momento, ejecuta: `sudo ./setup_kinect_linux.sh --uninstall`.*

#### 3. Directorio de Datos Persistentes del Usuario:
Debido a que el contenedor AppImage se monta en modo de solo lectura (SquashFS), Magic Sand sincroniza automáticamente las carpetas de configuración en una ruta mutable:
- **Predeterminado:** `~/Magic-Sand/data/`
- **Modo Portable:** Si existe una carpeta llamada `data` o `Magic-Sand-Data` junto al archivo `.AppImage`, se utilizará dicha carpeta local.

Los recursos del motor (`shaders/`, `ofxbraitsch/`, `*.ttf`) se actualizan automáticamente al cambiar de versión de AppImage, mientras que tus calibraciones (`calibration.xml`), ajustes del proyector, mapas de color y récords se conservan intactos.

#### 4. Compatibilidad Gráfica en Linux (NVIDIA / Intel / AMD):
- **Intel y AMD (Mesa / Gallium):** Soporte nativo completo en X11 y XWayland.
- **NVIDIA (Controladores Privativos y PRIME Offload):** Utiliza OpenGL 3.2 Core mediante GLFW 3.3 / GLVND sin empaquetar librerías gráficas/X11/libstdc++/USB del sistema anfitrión. Usa `--gpu=nvidia` en portátiles Optimus/PRIME o `--gl2` para GPUs antiguas. Ejecuta `./Magic-Sand-x86_64.AppImage --diagnostics` para diagnosticar controladores o enumeración USB.

---

## Calibración y Puesta en Marcha

Conecta y enciende el proyector y el sensor Kinect, y luego inicia el software.

Por defecto, la aplicación inicia en modo **configuración** (`setup`):
- En la ventana del operador se visualiza la imagen de profundidad o color de la Kinect.
- El proyector emite una imagen completamente blanca. Esto facilita alinear físicamente el proyector sobre la arena, verificar que el haz de luz cubra los bordes de la caja y comprobar la conectividad de la Kinect.
- El estado de la Kinect y el proyector se puede verificar en la ventana inferior izquierda de la interfaz.
- En modo configuración se puede ajustar y optimizar la inclinación y posición física de la Kinect y el proyector.

### Pasos para Calibrar
Para establecer la correspondencia geométrica entre el sensor de profundidad 3D y la ventana 2D del proyector:

1. **Alisa la arena** de la caja de la forma más uniforme y plana posible.
2. Comprueba que ves la imagen de profundidad o color de la Kinect en la ventana principal (activa **Advanced | Display kinect depth view** o **Advanced | Display kinect color view**).
3. Presiona **Calibration | Manually define sand region**.
4. Delimita la región de la arena dibujando un rectángulo con el ratón sobre la vista de la Kinect en la ventana del operador.
5. Presiona **Calibration | Automatically calibrate kinect & projector**: se proyectará secuencialmente una serie de tableros de ajedrez sobre la arena.
6. Cuando aparezca el aviso en pantalla, **cubre la caja de arena con un cartón o tabla plana de color claro** a una altura uniforme sobre la arena.
7. Haz clic en **OK**: se proyectará otra serie de tableros de ajedrez sobre la tabla para calibrar el plano de elevación.

Si la calibración concluye con éxito, el panel de estado se actualizará indicando que el sistema está listo.

![Animación del procedimiento de calibración](./art/calibration.gif)

### Consejos para una Buena Calibración:
- **Reducir el brillo del proyector:** Es muy recomendable calibrar con un nivel de brillo bajo en el proyector (o activando el modo Eco). Un brillo excesivo sobreexpone y deslumbra los patrones del tablero de ajedrez, saturando la cámara a color de la Kinect e impidiendo que reconozca con precisión las esquinas del ajedrez. Una vez calibrado el sistema, el brillo puede restablecerse a su nivel habitual.
- **Apagar o atenuar la iluminación de la habitación:** Dependiendo de las lámparas o luz ambiental, una iluminación fuerte puede lavar las esquinas de los tableros de ajedrez proyectados. Atenuar la luz facilita una detección rápida y precisa de los puntos de calibración.
- **Usar una cubierta perfectamente plana y mate:** Para la segunda fase de calibración, asegúrate de que el cartón o tabla sea totalmente plano y rígido (si se curva, el plano de altura quedará falseado). Además, utiliza una superficie con acabado **mate** (no brillante), ya que los materiales reflectantes causan rebotes que ciegan el sensor de profundidad infrarrojo de la Kinect.

#### Modo de Depuración de Calibración:
Si la calibración falla, activa la casilla **Advanced | Dump Debug** y repite el proceso. Se guardarán imágenes de diagnóstico en `data/DebugFiles/` (que en Linux AppImage corresponde a `~/Magic-Sand/data/DebugFiles/` o a la carpeta portable `./data/DebugFiles/`, y a la ruta mutable de usuario en instalaciones de solo lectura en Windows/macOS).

---

## Configuración Física: Montaje Invertido (Modo Inverted)

En instalaciones físicas permanentes, ferias de ciencias o museos, por cuestiones de espacio o estructura, suele ser necesario montar el proyector y la Kinect en el lado opuesto al que se sitúa el público o los jugadores.

Si se utiliza ese montaje sin invertir, los textos proyectados, los marcadores numéricos y los animales aparecerán al revés, y los peces y conejos parecerán desplazarse hacia atrás.

### Cómo Activar el Modo Invertido:
- **Desde la interfaz gráfica:** En el panel lateral izquierdo, despliega la carpeta **`Advanced`** y activa la casilla **`Inverted`**.
- **Desde el archivo de configuración:** En `settings/kinectProjectorSettings.xml`, establece:
  ```xml
  <Inverted>1</Inverted>
  ```

### Efecto Interno del Modo Invertido:
1. Aplica automáticamente una transformación geométrica de 180° (`ofRotateDeg(180.0f)` con traslación) a la ventana del proyector.
2. Recalcula los ángulos locales y vectores de desplazamiento de las criaturas vivas (`getOrientedAngle` y `getOrientedX`), de modo que peces, tiburones y conejos naden y caminen mirando siempre hacia adelante con respecto a la vista del público.
3. Orienta el HUD y las puntuaciones de cara a los usuarios alrededor de la arena, manteniendo la interfaz de control del operador perfectamente orientada en la pantalla de la laptop.

---

## Tabla de Atajos de Teclado y Controles

Todas las funciones de juego, herramientas de diagnóstico y capturas pueden accionarse mediante el teclado:

| Tecla | Modo / Contexto | Función y Descripción |
| :---: | :--- | :--- |
| <kbd>Espacio</kbd> | Modo `SETUP` | **Iniciar Aplicación:** Sale del modo de configuración y proyecta la topografía activa con curvas de nivel sobre la arena. |
| <kbd>Espacio</kbd> | Modo `RUNNING` | **Modela una Isla:** Inicia el juego (si está inactivo), o avanza de fase / valida el contorno actual durante la partida (si *The Sandimals* está inactivo). |
| <kbd>f</kbd> o <kbd>r</kbd> | Modo `RUNNING` | **The Sandimals / Terminar:** Inicia o detiene *The Sandimals* (Estándar, Nivel 2), o finaliza la partida activa de *Modela una Isla*. |
| <kbd>1</kbd> | Modo `RUNNING` | Inicia (o detiene, si está activo) *The Sandimals* en dificultad **Principiante Absoluto** (Nivel 0) cuando *Modela una Isla* está inactivo. |
| <kbd>2</kbd> | Modo `RUNNING` | Inicia (o detiene, si está activo) *The Sandimals* en dificultad **Novato** (Nivel 1) cuando *Modela una Isla* está inactivo. |
| <kbd>3</kbd> | Modo `RUNNING` | Inicia (o detiene, si está activo) *The Sandimals* en dificultad **Estándar** (Nivel 2) cuando *Modela una Isla* está inactivo. |
| <kbd>4</kbd> | Modo `RUNNING` | Inicia (o detiene, si está activo) *The Sandimals* en dificultad **Experto** (Nivel 3) cuando *Modela una Isla* está inactivo. |
| <kbd>m</kbd> | Modo `RUNNING` | Inicia el juego cooperativo **Los animales y sus madres** (cuando *Modela una Isla* está inactivo). |
| <kbd>c</kbd> | Cualquier Modo | **Captura RGB:** Captura y guarda en disco una fotografía de la cámara a color de la Kinect. |
| <kbd>d</kbd> | Cualquier Modo | **Captura de Profundidad:** Captura y guarda en disco la imagen filtrada del mapa de profundidad. |
| <kbd>t</kbd> | Modo `RUNNING` (Inactivo) | **Test en Tiempo Real:** Ejecuta pruebas de matching de contornos y puntos de referencia en vivo (`RealTimeTestMe`) cuando los juegos están inactivos. |
| <kbd>w</kbd> | Modo `RUNNING` (Inactivo) | **Test de Depuración:** Ejecuta rutinas de prueba y depuración para el juego de mapas (`DebugTestMe`) cuando los juegos están inactivos. |
| <kbd>F11</kbd> | Cualquier Ventana | **Proyector Pantalla Completa:** Alterna pantalla completa sin bordes en la ventana del proyector (útil con un solo monitor o en Wayland). |

---

## Juegos Educativos Integrados

Magic Sand incluye diversos juegos interactivos diseñados para aprender jugando con la arena.

### 1. Modela una Isla (Shape an Island)

El juego nació sabiendo que Dinamarca cuenta con más de [400 islas](https://en.wikipedia.org/wiki/List_of_islands_of_Denmark), buscando una dinámica para enseñar geografía y formas insulares. También se agregaron islas internacionales (como Australia, Islandia o Groenlandia).

El objetivo es modelar con arena una isla que coincida con la forma de una isla objetivo asignada al azar. Solo se evalúa el contorno perimetral exterior (no la altura de las montañas):

- Presiona <kbd>Espacio</kbd> para iniciar el juego: aparecerá una pantalla de bienvenida.
- Modela una isla grande en el centro de la caja (tienes 30 segundos). **No** debe tocar los bordes del arenero.
- La aplicación verificará si detectó una isla válida. Si no es así, te pedirá intentarlo nuevamente.
- Se anunciará el nombre de una isla (ej. *Australia*) y se proyectará su silueta de referencia.
- Dispones de **3 minutos (180 segundos)** para esculpir y perfeccionar las costas de la isla; en cualquier momento puedes presionar <kbd>Espacio</kbd> para ejecutar una evaluación intermedia y consultar tu similitud actual.
- Al finalizar el tiempo, se calcula la puntuación final y se compara contra la tabla de récords.

*Este juego fue presentado en eventos educativos en la isla danesa de Bornholm, tal como puede verse en este [video demostrativo](https://www.youtube.com/watch?v=dDMrxtH1hyU).*  
*(Desarrollado principalmente por Rasmus R. Paulsen).*

#### Cómo Agregar Nuevas Islas al Juego:
Es posible incorporar fácilmente nuevas islas y formas geográficas personalizadas:

1. **Ubicación de Datos:** Abre la carpeta `data/mapGame/ReferenceData/` (o `~/Magic-Sand/data/mapGame/ReferenceData/` en Linux).
2. **Prepara 3 Imágenes PNG** con el mismo identificador base (ej. `MiIsla`):
   - **`MiIsla_Splash.png`:** Pantalla de presentación y título que se proyecta al anunciar la isla al jugador.
   - **`MiIsla.png`:** Imagen de textura visual / satelital que se proyecta como guía sobre la arena.
   - **`MiIsla_GT.png`:** Máscara binaria **Ground Truth** (blanco puro `255` para la tierra emergida, negro puro `0` para el mar). El algoritmo de matching (`cv::findContours`) utiliza esta imagen para calcular la coincidencia geométrica.
3. **Registra la Isla en XML:** Abre el archivo `MapReferenceSettings.xml` y añade una nueva etiqueta `<map>` dentro de `<maps>`:
   ```xml
   <map id="9">
       <MapName>Nombre de Mi Isla</MapName>
       <GroundTruth>MiIsla</GroundTruth>
   </map>
   ```
El juego integrará automáticamente la nueva isla en la rotación aleatoria.

---

### 2. The Sandimals (Juego Competitivo para 2 Jugadores)

En este juego, la caja de arena se divide en dos mitades. Cada jugador solo tiene permitido mover la arena de su lado:
- **Objetivo:** Recolectar la mayor cantidad de **comida** y **pieles** posibles durante **3 minutos (180 segundos)**.
- **Pieles:** Se consiguen teniendo conejos habitando en la tierra de tu lado. A más conejos, más pieles por segundo.
- **Comida:** Se consigue teniendo peces nadando en el agua de tu lado. A más peces y más grandes, más comida por segundo.

Antes de comenzar, alisa la arena y crea un gran lago en el centro de la caja que atraviese ambas mitades.

Inicia la partida con <kbd>f</kbd> o <kbd>r</kbd> (modo Estándar), o presiona <kbd>1</kbd>, <kbd>2</kbd>, <kbd>3</kbd> o <kbd>4</kbd> según la dificultad deseada.

#### Comportamiento de los Peces:
- Cuerpo gris claro.
- Cantidad fija (**5, 15, 30 o 50** según los niveles de dificultad 0–3).
- Su velocidad depende de su tamaño; se desplazan en cardúmenes.
- Huyen de los tiburones (su centro se vuelve **rojo** al escapar).
- Tienen tiempo de vida limitado (su centro se torna **gris** cuando van a morir).
- Reaparecen junto al pez madre actual (el pez madre tiene el centro **rosa** y es el más longevo del lago).
- Si un tiburón se come a un pez, reaparece como pez cría junto al pez madre.
- Si quedan varados en tierra seca, buscan pendientes hacia abajo para regresar al agua.

#### Comportamiento de los Tiburones:
- Cuerpo blanco; **0, 1 o 2** tiburones según el nivel de dificultad 0–3 (`0` en Principiante, `1` en Novato y `2` en Estándar/Experto).
- Se mueven despacio y tienen el vientre **blanco** cuando están satisfechos.
- Su vientre se vuelve **negro** cuando tienen hambre.
- Su vientre se vuelve **rojo** cuando entran en cacería activa (se mueven muy rápido).
- Cazan a los peces más grandes cercanos; comer peces reduce su hambre.
- Si quedan atrapados sin agua o pasan demasiado tiempo sin comer, mueren y reaparecen donde haya mayor concentración de peces.
- Si quedan varados en tierra firme, descienden buscando agua.

#### Comportamiento de los Conejos:
- Cantidad fija (**1, 3, 6 o 10** según los niveles de dificultad 0–3).
- Se desplazan y se detienen sobre la tierra seca.

*Consejo Interactivo:* Los jugadores pueden juntar las manos en forma de cuenco para recoger y transportar peces y tiburones a través del arenero.  
*(Desarrollado principalmente por Rasmus R. Paulsen).*

---

### 3. Los Animales y sus Madres (The Animal and their Mothers)

En este juego cooperativo, aparecen en la arena un pez madre y un conejo madre. Los participantes deben ayudar a las crías a reunirse con sus madres cavando ríos a través de colinas o construyendo montañas y puentes de arena.

- Inicia presionando la tecla <kbd>m</kbd> en el teclado.  
*(Desarrollado principalmente por Thomas Wolf).*

---

## Desarrollo y Extensión de Magic Sand

### Código Fuente
El código fuente original está disponible en [GitHub](https://github.com/thomwolf/Magic-Sand).

### Dependencias
Magic Sand está basado en [openFrameworks](http://openframeworks.cc/) versión 0.12.1 y utiliza los siguientes addons:
- **Addons oficiales de openFrameworks:**
  - `ofxOpenCv`
  - `ofxKinect`
  - `ofxXmlSettings`
- **Addons comunitarios:**
  - [ofxCv](https://github.com/kylemcdonald/ofxCv)
  - [ofxParagraph](https://github.com/braitsch/ofxParagraph)
  - [ofxDatGui (versión forkeada)](https://github.com/thomwolf/ofxDatGui)
  - [ofxModal](https://github.com/braitsch/ofxModal)

### Arquitectura y Uso
La arquitectura se organiza principalmente alrededor de dos clases:
- `KinectProjector`: Gestiona la comunicación con el hardware, matrices de calibración y transformaciones entre sistemas de coordenadas 2D y 3D.
- `SandSurfaceRenderer`: Aplica shaders GLSL para transformar lecturas de elevación en gradientes de color con isolíneas proyectadas sobre la arena.

Un flujo típico de una aplicación en openFrameworks se estructura de la siguiente manera:

```cpp
std::shared_ptr<ofAppBaseWindow> projWindow;
std::shared_ptr<KinectProjector> kinectProjector;
std::unique_ptr<SandSurfaceRenderer> sandSurfaceRenderer;

void ofApp::setup() {
    kinectProjector = std::make_shared<KinectProjector>(projWindow);
    kinectProjector->setup(true);

    sandSurfaceRenderer = std::make_unique<SandSurfaceRenderer>(kinectProjector, projWindow);
    sandSurfaceRenderer->setup(true);
}

void ofApp::update() {
    kinectProjector->update();
    sandSurfaceRenderer->update();
}

void ofApp::drawProjWindow(ofEventArgs &args) {
    if (kinectProjector->GetApplicationState() != KinectProjector::APPLICATION_STATE_CALIBRATING) {
        sandSurfaceRenderer->drawProjectorWindow();
        fboVehicles.draw(0, 0);
    }
    kinectProjector->drawProjectorWindow();
}
```

### Referencia de Funciones de `KinectProjector`

#### 1. Funciones de Shaders
```cpp
void bind();
void unbind();
ofMatrix4x4 getTransposedKinectWorldMatrix();
ofMatrix4x4 getTransposedKinectProjMatrix();
```
*Nota:* El mapa `sampler2DRect` recibido en el shader está normalizado entre 0 y 1; la escala de conversión correspondiente se suministra como uniforme.

#### 2. Funciones de Conversión de Coordenadas y Elevación
Se manejan tres sistemas de coordenadas:
- **Coordenadas Kinect (2D):** `(x, y)` en píxeles, con origen en la esquina superior izquierda de la imagen del sensor.
- **Coordenadas del Mundo (3D):** `(x, y, z)` en milímetros con origen en el sensor Kinect (el eje Z representa la distancia frontal alejándose del sensor).
- **Coordenadas del Proyector (2D):** `(x, y)` en píxeles, con origen en la esquina superior izquierda de la ventana de proyección.

```cpp
ofVec2f worldCoordToProjCoord(ofVec3f vin);
ofVec3f projCoordAndWorldZToWorldCoord(float projX, float projY, float worldZ);
ofVec2f kinectCoordToProjCoord(float x, float y);
ofVec3f kinectCoordToWorldCoord(float x, float y);
ofVec2f worldCoordTokinectCoord(ofVec3f wc);
```

Cálculo de elevación respecto al plano base calibrado de la arena:
```cpp
float elevationAtKinectCoord(float x, float y);
float elevationToKinectDepth(float elevation, float x, float y);
ofVec2f gradientAtKinectCoord(float x, float y); // Pendiente/gradiente de la arena
```

#### 3. Funciones de Estado y Getters
```cpp
Application_state GetApplicationState(); // IDLE, SETUP, CALIBRATING, RUNNING
bool isCalibrated();
bool isImageStabilized();
bool isBasePlaneUpdated();
bool isCalibrationUpdated();

ofRectangle getKinectROI();
ofVec2f getKinectRes();
ofVec3f getBasePlaneNormal();
ofVec3f getBasePlaneOffset();
```

---

## Principales Diferencias con SARndbox

1. **Multiplataforma:** Magic Sand está concebido para funcionar tanto en Linux como en Windows y macOS, mientras que [SARndbox](https://github.com/KeckCAVES/SARndbox) está diseñado primordialmente para estaciones de trabajo bajo Linux.
2. **Requisitos Gráficos Ligeros:** SARndbox requiere tarjetas gráficas de alta gama para simulación hidrológica de fluidos (lluvia y escorrentía dinámica en tiempo real). Magic Sand está optimizado para funcionar en laptops y ordenadores domésticos estándar.
3. **Calibración Intuitiva:** Magic Sand emplea registro automático asistido por hardware y tableros de ajedrez proyectados, ofreciendo un proceso de calibración accesible sin necesidad de patrones físicos complejos de cuadrícula milimétrica.

---

## Licencia y Atribuciones

Este proyecto se distribuye bajo la licencia **GNU General Public License v2.0 (GPL-2.0)** - consulta el archivo [COPYING](COPYING) para conocer los términos legales completos.

### Linaje del Proyecto y Reconocimientos Académicos:
- **Concepto Original (SARndbox):** Creado por **Oliver Kreylos** y el equipo del centro KeckCAVES en la **Universidad de California, Davis** ([UC Davis AR Sandbox](https://arsandbox.ucdavis.edu)).
- **Calibración Cámara-Proyector:** Basada en [ofxKinectProjectorToolkit](https://github.com/genekogan/ofxKinectProjectorToolkit) por **Gene Kogan**.
- **Port a openFrameworks y Soporte Multiplataforma:** Desarrollado, diseñado y mantenido por **Thomas Wolf** ([thomwolf.io](https://thomwolf.io)).
- **Juegos Educativos y Algoritmos:** *Shape an Island*, *The Sandimals* y los motores de dificultad por niveles desarrollados por **Rasmus R. Paulsen** ([DTU Compute](http://people.compute.dtu.dk/rapa)).
- **Compatibilidad Linux Moderna y AppImage:** Reglas udev modernas, ampliación de búfer USB persistente, compatibilidad con Kinect for Windows v1 (Modelo 1473), persistencia de datos mutables y selección de backend X11/Wayland bajo GLFW 3.3.

---

## Registro de Cambios (Changelog)

### [2.0.0] - Modernización a openFrameworks 0.12.1, Multi-GPU y Correcciones QA
- Actualización completa de openFrameworks 0.9.3 a **openFrameworks 0.12.1** (C++17/C++20, GLFW 3.3, OpenGL 3.2 Core GLSL 150 con respaldo `--gl2`, `ofXml` pugixml y OpenCV 4).
- Pipeline AppImage actualizado a Ubuntu 22.04 con SHAs de addons fijados, purga de `libgomp`/GL/X11/libstdc++/libusb del anfitrión, opciones GLVND multi-GPU (`--gpu=auto|nvidia|mesa|software`, `--gl2`, `--wayland`, `--setup-kinect`, `--uninstall-kinect`, `--diagnostics`) y actualización automática de shaders/temas/fuentes entre versiones.
- Robustecimiento gráfico NVIDIA y estabilidad USB/Kinect: sincronización OpenGL `GLsync` entre actualización de FBO y proyector, `__GL_THREADED_OPTIMIZATIONS=0` por defecto, eliminado use-after-move, condiciones de carrera al publicar `storedframes` y giro continuo de CPU al 100% en `KinectGrabber`, corregido desbordamiento en `applySpaceFilter()` e inpainting, reconexión limpia `reinitKinect()` y watchdog progresivo fuera del hilo UI, reglas `udev` con `PULSE_IGNORE`/`ID_MM_DEVICE_IGNORE` para audio K4W, desactivación de autosuspensión USB en hubs padres, `libusb_set_auto_detach_kernel_driver` en todas las interfaces y búfer kernel `usbfs_memory_mb` de **128 MB**.
- Rendimiento, precisión y distribución: malla renderizada con `ofVboMesh`, FBO de curvas de nivel `GL_R16F` en GL 3.2 Core, cintas de quads y rectángulos rellenos en reemplazo de líneas gruesas, optimización de emparejamiento de islas (búsqueda gruesa-fina 5°/1°) y Boids, omisión de FBOs vacíos en reposo, corrección de listeners y animación de cierre en modales, respaldo de ventana única, reinicio y seguridad en calibración, límites en `CheckAndNormalizeKinectROI`, validación XML en `loadSettings`, condiciones de carrera/puntuación/canales de hilo y corrección de OOB/fugas/divisiones por cero en controladores y shaders; respaldo automático de ruta de datos editable en Linux/Windows/macOS y actualización de metadatos VS2022 (`x64`, `v143`, **C++20**) y Xcode (`10.15+`, **C++20**; ejecutar Project Generator -> Update de OF 0.12.1 para enlazar OpenCV 4).

### Mejoras Modernas de Linux y Portabilidad
- Generación de AppImage x86_64 portable.
- Script automatizado `setup_kinect_linux.sh` para reglas `udev`, blacklist de kernel y memoria de búfer USB.
- Soporte para carpetas de configuración mutables (`~/Magic-Sand/data/` y `./data/` local).
- Parche en `ofxKinect` para compatibilidad exclusiva con subdispositivo de cámara en Kinect for Windows v1 (Modelo 1473).
- Soporte para orientación física invertida (`Inverted` mode) en instalaciones con proyector posterior.

### [1.5.4.1](https://github.com/thomwolf/Magic-Sand/releases/tag/v1.5.4.1) - 10-10-2017
Lanzamiento de corrección de errores.
- **Agregado:** Binarios precompilados para Mac OS X.
- **Agregado:** Makefiles para Linux (experimentales).
- **Corrección de errores:** Corregido el procedimiento de calibración que no mostraba el tablero en la versión 1.5.4.

### [1.5.4](https://github.com/thomwolf/Magic-Sand/releases/tag/v1.5.4) - 23-09-2017
Lanzamiento menor de Magic-Sand-with-Games.
- **Agregado:** Contador de fotogramas por segundo (FPS) de la Kinect.
- **Agregado:** Archivos de proyecto para Xcode.
- **Agregado:** Filtro de fotograma completo.
- **Agregado:** Opción simple de InPainting para remover valores atípicos en el mapa de profundidad.
- **Agregado:** Mejoras en el escalado de la interfaz gráfica.
- **Agregado:** Función de depuración: Visualización de la ROI de la Kinect sobre el proyector.
- **Agregado:** Función de depuración: Impresión en consola de las coordenadas de profundidad al hacer clic izquierdo en el visor.
- **Agregado:** Registro de cambios (ChangeLog) al README.
- **Modificado:** Inversión de vectores de movimiento de los animales según la matriz de proyección para evitar que naden hacia atrás.
- **Modificado:** Actualización de la interfaz para el juego de animales; ahora actualiza el conteo de animales.
- **Modificado:** Ajuste de constantes en el juego de animales.
- **Modificado:** Modos de dificultad para principiante, novato, normal y experto (Teclas 1, 2, 3 y 4).
- **Corrección de errores:** El filtro espacial ahora filtra correctamente la ROI.

### [1.5.0](https://github.com/thomwolf/Magic-Sand/tree/v1.5) - 08-08-2017
Lanzamiento inicial de Magic Sand con juegos educativos integrados.
