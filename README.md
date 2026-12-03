# sm64ex (macOS nativo ARM64)

Build nativo de Super Mario 64 para macOS Apple Silicon con todas las dependencias aisladas dentro de `.local-tools/`.

## Requisitos dentro de la carpeta
- `baserom.us.z64` en la raíz del proyecto (para extraer assets).
- `.local-tools/` con GNU Make, `pkgconf`, SDL2 y GLEW compilados localmente.

## Compilar
```zsh
./build.sh
```
Limpiar compilación:
```zsh
./build.sh clean
```

## Ejecutar
```zsh
./run.sh
```
Por defecto usa `--savepath '!'`, así que la configuración y partidas (`sm64config.txt` y `sm64_save_file.bin`) se guardan dentro de `build/us_pc/` sin escribir fuera del proyecto.

Opciones útiles:
```zsh
./run.sh --skip-intro
./run.sh --fullscreen
```

## Depurar
1. Compila con símbolos de depuración (`DEBUG=1`):
```zsh
./build.sh clean && ./build.sh debug
```
2. Inicia el binario bajo `lldb`:
```zsh
./run.sh debug
```
Dentro de `lldb`, usa `run` para iniciar, `bt` para ver el backtrace si se detiene, y `quit` para salir.

---
_El README original quedó deprecado intencionalmente en [README.deprecated.md](README.deprecated.md)._
