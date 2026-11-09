"""Verificación de un candidato de C++ de Ventrik: estilo, compilación de las versiones y pruebas.

El candidato se pone en su lugar dentro de src/ solo mientras se compila y se prueba; después vuelve
el original, o se borra si el archivo era nuevo. Si el proceso se corta, queda build/combo_runs/restaurar.json
y la próxima corrida de combo_cycle.py o promover.py devuelve el original antes de empezar.
Lo usan tools/combo_cycle.py y tools/promover.py.
"""

from __future__ import annotations

import bisect
import contextlib
import ctypes
import json
import msvcrt
import os
import re
import shutil
import subprocess
import tempfile
import time
from collections.abc import Iterator
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RUNS = ROOT / "build" / "combo_runs"
PENDIENTE = RUNS / "restaurar.json"
RESPALDO = RUNS / "restaurar.original"
CANDADO = RUNS / "en_uso.lock"
VERSIONES = ("moderna", "clasica")
EXTENSIONES = {".cpp", ".h"}
TIMEOUT_COMPILAR_S = 3600
TIMEOUT_PRUEBA_S = 600
COLA_SALIDA = 4000
RESUMEN = re.compile(r"test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed")
ENLACE_DANADO = re.compile(r"\b(?:C1001|LNK1000)\b")
LINEA_DE_ERROR = re.compile(r"\b(?:error|warning|advertencia)\s+(?:C|LNK|MSB|D)\d{4}")
PROHIBIDAS = {
    "memcpy", "memmove", "strcpy", "strncpy", "strcat", "strncat", "sprintf", "vsprintf", "swprintf",
    "wsprintf", "wsprintfA", "wsprintfW", "lstrcpy", "lstrcpyA", "lstrcpyW", "lstrcat", "lstrcatA",
    "lstrcatW", "gets", "new",
}
TOKEN = re.compile(r"""
      (?P<cadena>(?:u8|u|U|L)?R"(?P<delim>[^()\\\s"]{0,16})\(.*?\)(?P=delim)"
               |(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*")
    | (?P<comentario>//[^\n]*|/\*.*?(?:\*/|\Z))
    | (?P<numero>\.?\d(?:[eEpP][+-]|[\w.'])*)
    | (?P<caracter>(?:u8|u|U|L)?'(?:\\.|[^'\\\n])*')
    | (?P<nombre>[A-Za-z_]\w*)
    | (?P<otro>\S)
""", re.VERBOSE | re.DOTALL)

_herramientas: dict[str, str] = {}


def visual_studio() -> str:
    if "vs" not in _herramientas:
        vswhere = (Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
                   / "Microsoft Visual Studio" / "Installer" / "vswhere.exe")
        hecho = subprocess.run([str(vswhere), "-latest", "-products", "*", "-version", "[17.0,18.0)", "-requires",
                                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                                "Microsoft.VisualStudio.Component.WinXP", "-property", "installationPath"],
                               capture_output=True, text=True, check=False)
        lineas = hecho.stdout.strip().splitlines()
        if not lineas:
            raise RuntimeError("no se encontró Visual Studio 2022 con C++ y soporte para XP (vswhere)")
        _herramientas["vs"] = lineas[0].strip()
    return _herramientas["vs"]


def cmake() -> str:
    if "cmake" not in _herramientas:
        propio = (Path(visual_studio()) / "Common7" / "IDE" / "CommonExtensions" / "Microsoft" / "CMake" / "CMake"
                  / "bin" / "cmake.exe")
        encontrado = str(propio) if propio.is_file() else shutil.which("cmake")
        if not encontrado:
            raise RuntimeError("no se encontró cmake.exe")
        _herramientas["cmake"] = encontrado
    return _herramientas["cmake"]


def a_crlf(texto: str) -> bytes:
    texto = normal(texto)
    if not texto.endswith("\n"):
        texto += "\n"
    return texto.replace("\n", "\r\n").encode("utf-8")


def ruta_corta(ruta: str) -> str:
    buffer = ctypes.create_unicode_buffer(1024)
    largo = ctypes.windll.kernel32.GetShortPathNameW(ruta, buffer, len(buffer))
    return buffer.value if 0 < largo < len(buffer) else ruta


def sin_raiz(texto: str) -> str:
    perfil = os.environ.get("USERPROFILE", "")
    for ruta, cambio in ((str(ROOT), "."), (ruta_corta(str(ROOT)), "."), (perfil, "~"), (ruta_corta(perfil), "~")):
        if len(ruta) > 3:
            for forma in {ruta, ruta.replace("\\", "/")}:
                texto = re.sub(re.escape(forma), cambio, texto, flags=re.IGNORECASE)
    return texto


def destino_valido(rel: str) -> Path:
    ruta = Path(rel)
    if ruta.is_absolute():
        raise ValueError(f"el destino tiene que ser relativo a la raíz del proyecto: {rel}")
    destino = (ROOT / ruta).resolve()
    if (ROOT / "src").resolve() not in destino.parents:
        raise ValueError(f"el destino tiene que quedar dentro de src/: {rel}")
    if destino.suffix.lower() not in EXTENSIONES:
        raise ValueError(f"el destino tiene que ser .cpp o .h: {rel}")
    return destino


def normal(texto: str) -> str:
    return texto.lstrip("﻿").replace("\r\n", "\n").replace("\r", "\n")


def marcas(texto: str) -> dict[tuple[str, str], list[int]]:
    saltos = [i for i, c in enumerate(texto) if c == "\n"]
    encontradas: dict[tuple[str, str], list[int]] = {}
    anterior = ""
    for match in TOKEN.finditer(texto):
        tipo, valor = match.lastgroup, match.group(0)
        linea = bisect.bisect_right(saltos, match.start()) + 1
        if tipo == "comentario":
            encontradas.setdefault((f"comentario {valor[:40]!r} (el proyecto no lleva comentarios)", valor),
                                   []).append(linea)
            continue
        if tipo == "nombre" and (valor in PROHIBIDAS or (valor == "delete" and anterior != "=")):
            encontradas.setdefault((f"{valor} está prohibido; usá std::vector, std::string, std::string_view, "
                                    "gsl::span o std::make_unique", valor), []).append(linea)
        anterior = valor
    for numero, linea_texto in enumerate(texto.split("\n"), 1):
        if "\t" in linea_texto:
            encontradas.setdefault(("tabulación (el proyecto sangra con 2 espacios)", "\t"), []).append(numero)
    return encontradas


def revisar_estilo(candidato: str, original: str | None) -> list[str]:
    antes = marcas(normal(original)) if original is not None else {}
    hallazgos: list[str] = []
    for clave, lineas in marcas(normal(candidato)).items():
        previas = len(antes.get(clave, []))
        if len(lineas) > previas:
            hallazgos.append(f"{clave[0]}: {len(lineas)} vez/veces y antes {previas} "
                             f"(líneas {', '.join(str(n) for n in lineas[:10])})")
    return hallazgos


def decodificar(datos: bytes) -> str:
    try:
        return datos.decode("utf-8")
    except UnicodeDecodeError:
        return datos.decode("oem", "replace")


class _Basico(ctypes.Structure):
    _fields_ = [("PerProcessUserTimeLimit", ctypes.c_int64), ("PerJobUserTimeLimit", ctypes.c_int64),
                ("LimitFlags", ctypes.c_uint32), ("MinimumWorkingSetSize", ctypes.c_size_t),
                ("MaximumWorkingSetSize", ctypes.c_size_t), ("ActiveProcessLimit", ctypes.c_uint32),
                ("Affinity", ctypes.c_size_t), ("PriorityClass", ctypes.c_uint32),
                ("SchedulingClass", ctypes.c_uint32)]


class _Extendido(ctypes.Structure):
    _fields_ = [("BasicLimitInformation", _Basico), ("IoInfo", ctypes.c_uint64 * 6),
                ("ProcessMemoryLimit", ctypes.c_size_t), ("JobMemoryLimit", ctypes.c_size_t),
                ("PeakProcessMemoryUsed", ctypes.c_size_t), ("PeakJobMemoryUsed", ctypes.c_size_t)]


def atar_hijos() -> None:
    if "trabajo" in _herramientas:
        return
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateJobObjectW.restype = ctypes.c_void_p
    kernel32.GetCurrentProcess.restype = ctypes.c_void_p
    kernel32.SetInformationJobObject.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_uint32]
    kernel32.AssignProcessToJobObject.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    trabajo = kernel32.CreateJobObjectW(None, None)
    limites = _Extendido()
    limites.BasicLimitInformation.LimitFlags = 0x2000 | 0x800
    if (not trabajo or not kernel32.SetInformationJobObject(trabajo, 9, ctypes.byref(limites), ctypes.sizeof(limites))
            or not kernel32.AssignProcessToJobObject(trabajo, kernel32.GetCurrentProcess())):
        print("AVISO: no se pudo atar los procesos de la compilación a este; si se corta, cerrá MSBuild y cl a mano")
    _herramientas["trabajo"] = str(trabajo)


def correr(comando: list[str], timeout: int, cwd: Path = ROOT) -> tuple[bool, str]:
    try:
        proceso = subprocess.Popen(comando, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   env={**os.environ, "MSBUILDDISABLENODEREUSE": "1"})
    except OSError as error:
        return False, f"NO SE PUDO EJECUTAR {comando[0]}: {error}"
    try:
        salida, _ = proceso.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(proceso.pid)], capture_output=True, check=False)
        salida, _ = proceso.communicate()
        return False, f"SIN TERMINAR tras {timeout} s: {' '.join(comando)}\n{decodificar(salida)}"
    return proceso.returncode == 0, f"código de salida {proceso.returncode}\n{decodificar(salida)}"


def errores_de(texto: str) -> str:
    vistas: list[str] = []
    for linea in texto.splitlines():
        limpia = re.sub(r"\s*\[[^\]]*\.vcxproj\]\s*$", "", linea.strip())
        if LINEA_DE_ERROR.search(limpia) and limpia not in vistas:
            vistas.append(limpia)
    return "\n".join(vistas[:60])


def compilar(version: str, objetivos: list[str]) -> tuple[bool, str]:
    carpeta = ROOT / "build" / version
    texto = ""
    if not (carpeta / "CMakeCache.txt").is_file():
        ok, texto = correr([cmake(), "--preset", version, f"-DCMAKE_GENERATOR_INSTANCE={visual_studio()}"],
                           TIMEOUT_COMPILAR_S)
        if not ok:
            return False, texto
    comando = [cmake(), "--build", "--preset", version, *(["--target", *objetivos] if objetivos else [])]
    ok, salida = correr(comando, TIMEOUT_COMPILAR_S)
    texto += salida
    if not ok and ENLACE_DANADO.search(salida):
        for patron in ("*.iobj", "*.ipdb"):
            for archivo in carpeta.rglob(patron):
                archivo.unlink(missing_ok=True)
        for archivo in (carpeta / "Release").glob("*.exe"):
            archivo.unlink(missing_ok=True)
        ok, salida = correr(comando, TIMEOUT_COMPILAR_S)
        texto += "\n--- reintento después de borrar el enlace incremental (.iobj, .ipdb, .exe) ---\n" + salida
    return ok, texto


ENLAZADO_EN = {
    "src/server/main.cpp": "ventrik_servidor.exe",
    "src/client/main.cpp": "ventrik.exe",
    "src/relay/main.cpp": "ventrik_relay.exe",
}


def probar(version: str, filtro: str, desde: float, rel: str = "") -> tuple[bool, str]:
    carpeta = ROOT / "build" / version / "Release"
    exe = carpeta / "ventrik_pruebas.exe"
    enlazado = carpeta / ENLAZADO_EN.get(Path(rel).as_posix(), exe.name)
    if not exe.is_file() or not enlazado.is_file() or enlazado.stat().st_mtime < desde:
        return False, (f"{enlazado.name} no se volvió a enlazar con el candidato puesto: compilá con el objetivo "
                       "ventrik_pruebas, o el archivo no forma parte de las pruebas")
    ok, texto = correr([str(exe), f"--test-case={filtro}"], TIMEOUT_PRUEBA_S, cwd=exe.parent.parent)
    resumen = RESUMEN.findall(texto)
    if not resumen:
        return False, texto + "\nNO APARECE EL RESUMEN DE DOCTEST (la prueba se cayó o no arrancó)"
    total, _, fallidas = (int(n) for n in resumen[-1])
    if total == 0:
        return False, texto + f"\nNINGUNA PRUEBA COINCIDE CON --test-case={filtro}"
    return ok and fallidas == 0, texto


def escribir(destino: Path, datos: bytes) -> None:
    destino.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporal = tempfile.mkstemp(dir=destino.parent, prefix=".combo-")
    try:
        with os.fdopen(descriptor, "wb") as handle:
            handle.write(datos)
            handle.flush()
            os.fsync(handle.fileno())
        for intento in range(6):
            try:
                os.replace(temporal, destino)
                return
            except PermissionError:
                if intento == 5:
                    raise
                time.sleep(0.5)
    finally:
        with contextlib.suppress(OSError):
            os.unlink(temporal)


def restaurar_pendiente() -> str | None:
    if not PENDIENTE.is_file():
        return None
    datos = json.loads(PENDIENTE.read_text(encoding="utf-8"))
    destino = destino_valido(datos["destino"])
    if datos["existia"]:
        escribir(destino, RESPALDO.read_bytes())
    else:
        destino.unlink(missing_ok=True)
    PENDIENTE.unlink()
    RESPALDO.unlink(missing_ok=True)
    return datos["destino"]


@contextlib.contextmanager
def candado() -> Iterator[None]:
    RUNS.mkdir(parents=True, exist_ok=True)
    with open(CANDADO, "a+b") as handle:
        handle.seek(0)
        try:
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise SystemExit("ERROR: otra corrida de combos o una promoción está usando build/ en esta carpeta; "
                             "esperá a que termine") from None
        atar_hijos()
        devuelto = restaurar_pendiente()
        if devuelto:
            print(f"AVISO: se devolvió el original de {devuelto}, que había quedado puesto por una corrida cortada")
        try:
            yield
        finally:
            handle.seek(0)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)


@contextlib.contextmanager
def puesto(rel: str, datos: bytes) -> Iterator[dict[str, bool]]:
    destino = destino_valido(rel)
    restaurar_pendiente()
    existia = destino.is_file()
    if existia:
        escribir(RESPALDO, destino.read_bytes())
    escribir(PENDIENTE, json.dumps({"destino": rel, "existia": existia}).encode("utf-8"))
    estado = {"quedar": False}
    try:
        escribir(destino, datos)
        yield estado
    finally:
        if estado["quedar"]:
            PENDIENTE.unlink(missing_ok=True)
            RESPALDO.unlink(missing_ok=True)
        else:
            restaurar_pendiente()


def seccion(titulo: str, ok: bool, texto: str) -> str:
    cuerpo = texto if ok else f"{texto[-COLA_SALIDA:]}\n\nERRORES Y ADVERTENCIAS:\n{errores_de(texto) or '(ninguno reconocido)'}"
    return f"===== {titulo}: {'bien' if ok else 'FALLÓ'} =====\n{cuerpo}\n"


def verificar(texto: str, rel: str, filtro: str, versiones: list[str], objetivos: list[str],
              quedar: bool = False) -> tuple[bool, str]:
    if not versiones:
        return False, "no hay ninguna versión para compilar"
    destino = destino_valido(rel)
    original = destino.read_bytes().decode("utf-8", "replace") if destino.is_file() else None
    hallazgos = revisar_estilo(texto, original)
    if hallazgos:
        return False, "ESTILO: el candidato agrega lo que las reglas del proyecto no permiten\n" + "\n".join(hallazgos)
    partes: list[str] = []
    desde = time.time() - 2
    with puesto(rel, a_crlf(texto)) as estado:
        for version in versiones:
            for titulo, paso in ((f"{version}: compilar", lambda: compilar(version, objetivos)),
                                 (f"{version}: pruebas {filtro}", lambda: probar(version, filtro, desde, rel))):
                inicio = time.monotonic()
                ok, salida = paso()
                partes.append(seccion(f"{titulo} ({time.monotonic() - inicio:.0f} s)", ok, sin_raiz(salida)))
                if not ok:
                    return False, "\n".join(partes)
        estado["quedar"] = quedar
    return True, "\n".join(partes)
