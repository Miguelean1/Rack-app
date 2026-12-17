# Rack

Rack es un widget para Windows que organiza tus archivos, carpetas y accesos directos en un pequeño botón circular flotante. Cada sector de color del círculo es un **rack**: al pulsarlo, se abre un panel con su contenido.

Está escrito en C++17 con la API de Windows (Win32 y GDI+), sin dependencias externas. Es un único `.exe` que no necesita instalación.

## Características

- De 3 a 9 racks, cada uno con su color y su nombre.
- Varios paneles abiertos a la vez, siempre sin solaparse.
- Arrastrar y soltar entre el Explorador y los racks, y de un rack a otro, también sobre los sectores del botón.
- Un rack puede hacer de papelera.
- Botón fijado al escritorio o superpuesto a las demás ventanas.
- Uso completo con teclado y compatible con lectores de pantalla.
- Tres tamaños de botón: pequeño, mediano y grande.
- Cuatro paletas de color (Original, Cálida, Fría y Oscura) y una **Personalizada** con tus propios colores.
- Adaptado al escalado de cada monitor.
- Recuerda su posición y puede iniciarse con Windows.
- Sin permisos de administrador.

## Uso

### Botón

| Acción | Resultado |
| --- | --- |
| Clic en un sector | Abre o cierra su rack |
| Clic en un sector y `Ctrl+V` | Pega en ese rack los archivos copiados o cortados |
| Soltar archivos en un sector | Los mueve a ese rack y lo abre |
| Arrastrar | Mueve el botón |
| Doble clic en el centro | Abre las opciones |
| Clic derecho en un sector | Menú con **Cambiar nombre…**, **Opciones…** y **Salir** |
| Clic derecho en el centro | Menú con **Opciones…** y **Salir** |
| `Ctrl+Alt+R`, o volver a abrir Rack | Trae el botón al frente y le da el foco |

### Panel de un rack

| Acción | Resultado |
| --- | --- |
| Doble clic en un elemento | Lo abre y cierra el panel |
| Clic en **Añadir** | Permite elegir un archivo o una carpeta |
| Soltar archivos en el panel | Los mueve al rack |
| Arrastrar un elemento fuera | Lo lleva a otra carpeta o a otro rack |
| Clic derecho en un elemento | Menú del Explorador (abrir con, enviar a, cortar, cambiar nombre, propiedades…) y **Quitar del rack** |
| Clic derecho en el resto del panel | Menú de la carpeta del rack: **Pegar**, **Nuevo**, **Propiedades**… |
| Clic en el nombre | Permite editarlo: Intro guarda y Esc cancela |
| Rueda del ratón | Desplaza el contenido si no cabe entero |

Los paneles se cierran al pasar a otra aplicación. Tras quitar un elemento, **Deshacer** aparece durante 10 segundos en la cabecera. Los elementos que ya no existen se muestran atenuados.

Las referencias a otros equipos (`\\servidor\…`) se muestran con el icono de su tipo y no se comprueban hasta que las usas: así, abrir un rack no envía tus credenciales de Windows a ese servidor.

### Teclado

| Tecla | En el botón | En un panel |
| --- | --- | --- |
| Flechas | Cambia de rack | Cambia de elemento |
| `Tab` | Recorre los racks y el centro | |
| `1` a `9` | Abre ese rack | |
| `Intro` o `Espacio` | Abre el rack, o las opciones en el centro | Abre el elemento |
| `F2` | | Cambia el nombre del archivo |
| `Supr` | | Quita el elemento del rack, sin borrar el archivo |
| `Ctrl+V` | Pega archivos en el rack elegido | Pega archivos en el rack |
| `Ctrl+Z` | | Deshace lo quitado |
| `Menú` o `Mayús+F10` | Menú del rack | Menú del elemento |
| `Esc` | Cierra los paneles | Cierra el panel y vuelve al botón |

### Opciones

Permiten elegir el número de racks, el tamaño del círculo (**Pequeño**, **Mediano** o **Grande**), la posición del botón, el color y el nombre de cada uno, una paleta, si se muestra el número de cada rack (**Numerar racks**) y si Rack arranca al iniciar sesión (**Iniciar con Windows**). Los cambios se guardan al pulsar **Aplicar**.

- **Fijado al escritorio** (por defecto): el botón queda debajo de las ventanas y sigue visible al mostrar el escritorio con `Win+D`.
- **Superpuesto**: el botón queda siempre por encima de las demás ventanas.
- **Personalizada**: al cambiar el color de un rack, tus nueve colores se guardan en esta paleta. Puedes usar otra y volver a ella cuando quieras. Si retocas un color partiendo de otra paleta, Rack pregunta antes de sustituir la tuya.
- **Mate** (desactivado por defecto): el botón se ve opaco y con los colores menos saturados. No cambia los colores guardados ni las paletas.
- **Papelera**: el cubo que hay junto a cada nombre convierte ese rack en papelera. Solo puede haber una, y el rack tiene que estar vacío; al pulsarlo otra vez, vuelve a ser un rack normal.

Si reduces el número de racks, los que dejan de verse conservan su contenido y reaparecen al aumentarlo.

## Qué pasa con tus archivos

Depende de cómo los añadas:

- **Al soltarlos en un panel o en un sector, se mueven** de su ubicación original a la carpeta del rack. Si ya hay uno con el mismo nombre, el nuevo se guarda como `nombre (2)`; nunca se sobrescribe. Si tarda, se ve el progreso; si no se puede mover, Rack avisa y ofrece añadirlo como referencia.
- **Con Añadir, se guarda una referencia.** El archivo se queda donde estaba. Al arrastrarlo fuera del rack se crea un acceso directo.
- **Con `Ctrl+V` o Pegar,** se copian si los copiaste y se mueven si los cortaste, como en el Explorador.

**En el rack que hace de papelera** no se guarda nada: lo que sueltes va a la papelera de Windows, previa confirmación, y desde allí se recupera o se borra. Si era una referencia, se envía el archivo original. Los archivos de unidades sin papelera, como las de red, se rechazan y se quedan donde están. Un clic en ese sector abre la papelera.

**Quitar del rack** solo retira el elemento del panel, no borra el archivo. Si se había movido al rack, sigue en la carpeta de este.

Las demás opciones del clic derecho son las de Windows y actúan sobre el archivo real: **Eliminar** lo envía a la papelera, también si en el rack solo había una referencia. Lo que se pega o se crea en la carpeta del rack desde ese menú aparece en el panel.

| Contenido | Ubicación |
| --- | --- |
| Archivos de cada rack | `%USERPROFILE%\Rack\RackN` o `RackN-Nombre` |
| Configuración y referencias | `%APPDATA%\Rack\config.ini` |

Si vienes de una versión anterior, llamada DeskPetal, Rack traslada tus datos a estas carpetas al arrancar.

## Inicio con Windows y actualizaciones

Al activar **Iniciar con Windows**, Rack se copia a `%LOCALAPPDATA%\Programs\Rack\Rack.exe` y es esa copia la que arranca con la sesión. También se añade **Rack** al menú Inicio, para volver a abrirlo si lo cierras. Después puedes mover o borrar el `.exe` original.

Para actualizar, abre el `Rack.exe` nuevo: cierra el que esté abierto, sustituye la copia y la inicia. Una versión más antigua nunca reemplaza a una más nueva. Al desactivar la opción, la copia y el acceso directo no se borran.

## Desinstalar

En las opciones, **Desinstalar…** pide tres confirmaciones y después borra:

- El programa: el `.exe` que se está ejecutando y la copia fija. Si guardas otros `.exe` de Rack en otras carpetas, esos no se tocan.
- La entrada de inicio con Windows y el acceso directo del menú Inicio.
- La configuración, incluida la lista de referencias.

**Tus archivos no se borran.** Los que moviste a los racks siguen en `%USERPROFILE%\Rack`; de ahí solo se quitan las carpetas vacías.

Antes de entregar una versión nueva, sube el número en `res/app.rc` y `res/app.manifest`.

## Compilar

Necesitas Windows 10 u 11 y Visual Studio 2022 o posterior con la carga de trabajo **Desarrollo para el escritorio con C++**, que incluye CMake.

Desde *Developer PowerShell for VS*, en la raíz del repositorio:

```powershell
cmake -S Rack -B Rack/build
cmake --build Rack/build --config Release
.\Rack\build\Release\Rack.exe
```

También puedes abrir la carpeta `Rack` en Visual Studio con *Archivo → Abrir → Carpeta…*.

El proyecto incluye configuración para MinGW-w64:

```powershell
cmake -S Rack -B Rack/build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build Rack/build
```

Publica los ejecutables compilados con Visual Studio: solo esos llevan Control Flow Guard y la carga de DLL limitada a System32.

### Comprobar una descarga

Al compilar se crea también `Rack.exe.sha256`. Publícalo junto al ejecutable; quien lo descargue puede comparar ese valor con el de su copia:

```powershell
Get-FileHash .\Rack.exe
```

El ejecutable no está firmado, así que Windows puede avisar la primera vez que se abre.

## Estructura

```
Rack/
├── CMakeLists.txt
├── res/
│   ├── app.manifest      Escalado por monitor, compatibilidad y permisos
│   ├── rack.ico          Icono de la aplicación
│   └── app.rc            Manifiesto e icono incrustados e información de versión
└── src/
    ├── main.cpp          Entrada, instancia única y bucle de mensajes
    ├── ButtonWindow.*    Botón circular y colocación de los paneles
    ├── RackPanel.*       Panel de un rack: elementos, arrastrar y soltar
    ├── OptionsWindow.*   Ventana de opciones
    ├── ShellMenu.*       Menú contextual del Explorador y cambio de nombre de archivos
    ├── NameTip.*         Etiqueta flotante con el nombre completo
    ├── PanelLayout.h     Búsqueda de huecos para que los paneles no se solapen
    ├── Config.h          Configuración, carpetas de datos y migración
    ├── Autostart.h       Inicio automático con Windows
    ├── Install.h         Copia fija del ejecutable y actualizaciones
    ├── Shortcut.h        Acceso directo en el menú Inicio
    ├── Trash.h           Envío a la papelera de Windows
    ├── Uninstall.h       Desinstalación sin tocar los archivos del usuario
    ├── Logo.h            Logotipo vectorial del centro del botón
    ├── Access.h          Nombres para lectores de pantalla
    ├── Theme.h           Colores y utilidades de dibujo comunes
    └── Win32.h           Cabecera común de Windows y GDI+
```

Los tres tamaños, el hueco central, la separación y la transparencia del botón son constantes al principio de `ButtonWindow.cpp`. Los colores de la interfaz y los radios están en `Theme.h`; los de las paletas, en `OptionsWindow.cpp`, salvo la Original, que está en `Config.h`.

## Limitaciones actuales

- Si otro programa ya usa `Ctrl+Alt+R`, ese atajo no funciona en Rack.
