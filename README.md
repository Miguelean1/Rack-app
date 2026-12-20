<div align="center">

<img src="docs/portada.png" alt="Rack: un botón circular de cuatro colores junto al panel abierto del rack Trabajo, con carpetas y documentos" width="840">

<br><br>

**Un botón flotante para Windows que guarda tus archivos, carpetas y accesos directos en racks de colores.**

![Windows 10 y 11](https://img.shields.io/badge/Windows-10%20%7C%2011-3A5884?style=flat-square)
![C++17](https://img.shields.io/badge/C%2B%2B-17-B84E36?style=flat-square)
![Sin dependencias](https://img.shields.io/badge/dependencias-ninguna-347054?style=flat-square)
![Sin telemetría](https://img.shields.io/badge/telemetr%C3%ADa-ninguna-D6A43C?style=flat-square)
[![Licencia MIT](https://img.shields.io/badge/licencia-MIT-7C4864?style=flat-square)](LICENSE)

[**Descargar**](https://github.com/Miguelean1/Rack-app/releases/latest) ·
[Primeros pasos](#primeros-pasos) ·
[Guía de uso](#guía-de-uso) ·
[Tus archivos](#qué-pasa-con-tus-archivos) ·
[Compilar](#compilar)

</div>

---

Cada sector de color del círculo es un **rack**. Púlsalo y se abre un panel con lo que hayas guardado dentro; suelta archivos encima y quedan recogidos. El resto del tiempo, Rack es solo un pequeño botón en tu escritorio.

## Por qué Rack

- **Ligero.** Un único `.exe` de unos 300 KB, sin instalador ni permisos de administrador. En reposo no gasta procesador.
- **Privado.** No se conecta a Internet, no recoge datos y no necesita cuenta.
- **Cuidadoso con tus archivos.** Al soltar uno nunca sobrescribe otro con el mismo nombre, y quitar algo de un rack no lo borra.
- **Para todos.** Se maneja entero con el teclado y funciona con lectores de pantalla.

## Primeros pasos

1. Descarga `Rack.exe` desde la [última versión](https://github.com/Miguelean1/Rack-app/releases/latest) y ábrelo.
2. **Arrastra** unos archivos hasta un color del círculo: se guardan en ese rack y se abre su panel.
3. Haz **doble clic** en lo que quieras abrir. Para mostrar u ocultar el panel, pulsa su color.
4. Haz **doble clic en el centro** para elegir colores, nombres y número de racks.

> [!IMPORTANT]
> Al soltar archivos en un rack, **se mueven** a su carpeta. Si prefieres que se queden donde están, usa el botón **Añadir** del panel.

> [!NOTE]
> El ejecutable no está firmado, así que Windows puede avisar la primera vez que lo abras. Puedes [comprobar la descarga](#comprobar-una-descarga).

## Todo a la vista, sin estorbar

<div align="center">
<img src="docs/paneles.png" alt="Cuatro paneles abiertos alrededor del botón, sin solaparse: Estudios, Fotos, Música y Trabajo" width="840">
</div>

<br>

- **Varios paneles a la vez**, siempre sin solaparse.
- **Arrastrar y soltar** entre el Explorador y los racks, y de un rack a otro.
- **El clic derecho de siempre**, con las opciones del Explorador.
- **Una papelera a mano**, si quieres que un rack haga de ella.
- **En el escritorio o por encima de todo:** tú decides dónde se queda el botón.
- **Nítido en cualquier pantalla**, porque se adapta al escalado de cada monitor.

## A tu gusto

<div align="center">
<img src="docs/paletas.png" alt="El botón con las paletas Original, Cálida, Fría y Oscura y con una personalizada, con distinto número de racks" width="840">
</div>

<br>

De 3 a 9 racks, tres tamaños, cuatro paletas y una más con tus propios colores. Todo se cambia en una sola ventana:

<div align="center">
<img src="docs/opciones.png" alt="Ventana de opciones de Rack: número de racks, tamaño, posición, colores, nombres y paletas" width="480">
</div>

<br>

| Opción | Qué hace |
| --- | --- |
| **Fijado al escritorio** | El botón queda debajo de las ventanas y sigue visible con `Win+D`. Es la opción inicial |
| **Superpuesto** | El botón queda siempre por encima de las demás ventanas |
| **Papelera** (el cubo junto a cada nombre) | Convierte ese rack en papelera. Solo puede haber una y el rack tiene que estar vacío |
| **Mate** | Botón opaco y con colores menos saturados. No cambia los colores guardados |
| **Personalizada** | Guarda tus colores en una paleta propia, para volver a ella cuando quieras |
| **Numerar racks** | Muestra el número de cada rack |
| **Iniciar con Windows** | Abre Rack al iniciar sesión |

Los cambios se guardan al pulsar **Aplicar**. Si retocas un color partiendo de otra paleta, Rack pregunta antes de sustituir la tuya. Si reduces el número de racks, los que dejan de verse conservan su contenido y reaparecen al aumentarlo.

## Guía de uso

### El botón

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

### El panel de un rack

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

### Atajos de teclado

<details>
<summary><b>Ver todos los atajos</b></summary>

<br>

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

</details>

> [!TIP]
> `Ctrl+Alt+R` trae el botón al frente desde cualquier programa. Si otra aplicación ya usa ese atajo, no funcionará en Rack.

## Qué pasa con tus archivos

| Si los… | Rack… |
| --- | --- |
| **Sueltas** en un panel o en un sector | Los **mueve** a la carpeta del rack |
| Eliges con **Añadir** | Guarda una **referencia**: el archivo se queda donde estaba |
| Pegas con **`Ctrl+V`** | Los **copia** si los copiaste y los **mueve** si los cortaste |
| **Quitas del rack** | Los retira del panel, pero **no los borra** |

- **Si sueltas un nombre repetido,** el nuevo se guarda como `nombre (2)`; nunca se sobrescribe.
- **Si no se puede mover un archivo,** Rack avisa y ofrece añadirlo como referencia.
- **Al sacar una referencia** arrastrándola, se crea un acceso directo.
- **Al quitar un archivo que se había movido,** sigue en la carpeta del rack.

> [!WARNING]
> Las demás opciones del clic derecho son las de Windows y actúan sobre el archivo real. **Eliminar** lo envía a la papelera, también si en el rack solo había una referencia.

<details>
<summary><b>El rack que hace de papelera</b></summary>

<br>

No guarda nada: lo que sueltes va a la papelera de Windows, previa confirmación, y desde allí se recupera o se borra. Si era una referencia, se envía el archivo original. Los archivos de unidades sin papelera, como las de red, se rechazan y se quedan donde están. Un clic en ese sector abre la papelera.

</details>

<details>
<summary><b>Dónde se guarda todo</b></summary>

<br>

| Contenido | Ubicación |
| --- | --- |
| Archivos de cada rack | `%USERPROFILE%\Rack\RackN` o `RackN-Nombre` |
| Configuración y referencias | `%APPDATA%\Rack\config.ini` |
| Copia del programa, si se inicia con Windows | `%LOCALAPPDATA%\Programs\Rack\Rack.exe` |

Lo que se pega o se crea en la carpeta del rack desde su menú aparece en el panel. Si vienes de una versión anterior, llamada DeskPetal, Rack traslada tus datos a estas carpetas al arrancar.

</details>

<details>
<summary><b>Archivos de otros equipos de la red</b></summary>

<br>

Las referencias a otros equipos (`\\servidor\…`) se muestran con el icono de su tipo y no se comprueban hasta que las usas: así, abrir un rack no envía tus credenciales de Windows a ese servidor.

</details>

## Instalar, actualizar y desinstalar

**Iniciar con Windows.** Al activarlo, Rack se copia a una carpeta fija, y es esa copia la que arranca con la sesión. También se añade al menú Inicio. Después puedes mover o borrar el `.exe` original. Al desactivar la opción, la copia y el acceso directo no se borran.

**Actualizar.** Abre el `Rack.exe` nuevo: cierra el que esté abierto, sustituye la copia y la inicia. Una versión más antigua nunca reemplaza a una más nueva.

**Desinstalar.** En las opciones, **Desinstalar…** pide tres confirmaciones y borra el programa, su configuración, el inicio con Windows y el acceso directo. Si guardas otros `.exe` de Rack en otras carpetas, esos no se tocan.

**Tus archivos no se borran:** los que moviste a los racks siguen en `%USERPROFILE%\Rack`; de ahí solo se quitan las carpetas vacías.

### Comprobar una descarga

Cada versión incluye `Rack.exe.sha256`. Compara su contenido con el resultado de este comando:

```powershell
Get-FileHash .\Rack.exe
```

## Compilar

Necesitas Windows 10 u 11 y Visual Studio 2022 o posterior con la carga de trabajo **Desarrollo para el escritorio con C++**, que incluye CMake. Desde *Developer PowerShell for VS*, en la raíz del repositorio:

```powershell
cmake -S Rack -B Rack/build
cmake --build Rack/build --config Release
.\Rack\build\Release\Rack.exe
```

También puedes abrir la carpeta `Rack` en Visual Studio con *Archivo → Abrir → Carpeta…*.

<details>
<summary><b>Compilar con MinGW-w64</b></summary>

<br>

```powershell
cmake -S Rack -B Rack/build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build Rack/build
```

</details>

<details>
<summary><b>Preparar una versión nueva</b></summary>

<br>

1. Sube el número en `res/app.rc` y `res/app.manifest`.
2. Compila con Visual Studio: solo esos ejecutables llevan Control Flow Guard y la carga de DLL limitada a System32.
3. Publica juntos `Rack.exe` y `Rack.exe.sha256`, que se crea al compilar.

</details>

<details>
<summary><b>Estructura del código</b></summary>

<br>

Escrito en C++17 con la API de Windows (Win32 y GDI+).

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

</details>

<br></br>
Si has llegado leyendo hasta esta parte, muchas gracias! Esta es la imagen que me inspiró a trabajar en este proyecto:
<div align ="center">
<img src="docs/capturaPrevia.png" alt="Rack: un botón circular de cuatro colores junto al panel abierto del rack Trabajo, con carpetas y documentos" width="600">

</div>

## Licencia

Rack se distribuye con la [licencia MIT](LICENSE): puedes usarlo, modificarlo y compartirlo, también con fines comerciales, si conservas el aviso de autoría.
