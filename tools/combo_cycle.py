"""Ciclo de desarrollo con los combos de OmniRoute para el código de Ventrik (herramienta, no del producto).

Decisión del dueño (2026-11-09), igual que tokensaver/scripts/combo_cycle.py:
  1. una sola pasada: generador -> auditor -> refinador, una vez (nunca se repite);
  2. verificación: estilo, compilar la moderna y correr la prueba; si pasa, la clásica. Si falla, solo el
     generador corrige, con una llamada, el archivo y solo las líneas del error (error_puntual: C####, LNK####,
     fallos de doctest con archivo y línea), hasta --max-correcciones [3], un nivel de combo más en cada una;
  3. si ninguna pasa, una última corrección con --modelo-final [anthropic/claude-opus-5-5, API del dueño,
     nunca OAuth], con el último error y los de las vueltas anteriores. --modelo-final off la apaga;
  4. tope de --max-lineas [150] líneas escritas por el combo (nuevas o cambiadas; en un archivo nuevo, todas):
     si lo pasa, cuenta como error a corregir.
Si Opus tampoco pasa, lo escribe Claude a mano y lo anota en docs/estado.md.
Todo lo intermedio queda en build/combo_runs/<id>/ y por consola sale solo un resumen. El candidato NO
queda en src/: lo revisa Claude y entra con tools/promover.py.

Uso:
    python tools/combo_cycle.py --pedido pedidos/X.md --salida src/carpeta/archivo.cpp --prueba "nombre*"
        [--contexto tests/prueba_x.cpp src/carpeta/archivo.h ...] [--versiones moderna clasica]
        [--objetivo ventrik_pruebas ...] [--max-correcciones 3] [--max-lineas 150] [--modelo-final M|off]
        [--sin-refinador]
--prueba es el filtro de doctest (--test-case=) de ventrik_pruebas.exe. Sin --objetivo se compila todo.
Adaptado de tokensaver/scripts/combo_cycle.py (docs/flujo-combos-omniroute.md).
"""

from __future__ import annotations

import argparse
import datetime as dt
import difflib
import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from email.message import Message
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from combo_niveles import combo_del_paso  # noqa: E402
from combo_pc import intentar_pc, presupuesto_pc  # noqa: E402
from combo_verificar import RUNS, ROOT, VERSIONES, candado, destino_valido, sin_raiz, verificar  # noqa: E402

ERRORES = RUNS / "errores_proveedor.log"
CONTEXTO: dict[str, str] = {"corrida": "-", "ciclo": "-", "pedido": "-"}
URL = "http://127.0.0.1:20128/v1/chat/completions"
HEADERS = {
    "Content-Type": "application/json",
    "Authorization": "Bearer local",
    "x-omniroute-compression": "off",
}
COMBOS = {"generador": "combo/generador", "auditor": "combo/auditor", "refinador": "combo/refinador"}
CICLO = 1
CARPETAS_PRIVADAS = ("build/", "out/", ".git/", ".claude/", ".vs/", "fuzz/corpus/", "fuzz/crashes/")
EXTENSIONES_PRIVADAS = {".db", ".sqlite", ".sqlite3", ".dat", ".vkid", ".vkservidor", ".key", ".pem", ".pfx",
                        ".p12", ".crt", ".cer", ".bak", ".log"}
CARPETAS_NUEVAS = ("pedidos/", "tests/")
REGISTRY = (Path(os.environ.get("APPDATA", "")) / "npm" / "node_modules" / "omniroute" / "open-sse" / "config"
            / "providers" / "registry")
ANTHROPIC_API = "anthropic"
TIMEOUT_S = 900
MAX_TOKENS = 16000
MAX_CONTINUATIONS = 3
LOG_TAIL = 6000
LOG_CORTO = 1500
LINEA_LARGA = 400
MAX_LINEAS = 150
MODELO_FINAL = "anthropic/claude-opus-5-5"
LINEA_DE_ERROR = re.compile(
    r"^===== .*FALLÓ|\b(?:fatal\s+)?(?:error|warning)\s+(?:C|LNK|MSB|D|RC)\d{4}|\bERROR:|^\s*values:|\bTEST CASE:|"
    r"\b(?:CRASHED|THREW)\b|CMake Error|^ESTILO|vez/veces y antes|^TOPE DE LÍNEAS|NO APARECE EL RESUMEN|"
    r"NINGUNA PRUEBA COINCIDE|no se volvió a enlazar|no hay ninguna versión|^SIN TERMINAR", re.MULTILINE)
CODE_BLOCK = re.compile(r"```[a-zA-Z0-9_+-]*\r?\n(.*?)```", re.DOTALL)
THINK_BLOCK = re.compile(r"<think>.*?(?:</think>|$)", re.DOTALL)

REGLAS = """REGLAS FIJAS DEL PROYECTO VENTRIK (valen siempre, aunque el pedido no las repita):
- C++17 para Windows. El mismo archivo se compila en dos versiones: la moderna (x64, Visual Studio 2022, toolset v143) y la clásica (Win32, toolset v141_xp, el compilador de Visual Studio 2017, para Windows XP SP3). Usá solo lo de C++17 que acepte el compilador de Visual Studio 2017. Nada de C++20 (concepts, designated initializers, std::span, char8_t, <format>, ranges, operator<=>) ni de std::filesystem.
- Advertencias como errores en las dos (/W4 /WX): nada sin usar, ninguna conversión con pérdida sin static_cast, nada de comparar con signo contra sin signo, nada de variables que tapen a otras.
- Prohibido memcpy, memmove, strcpy, strcat, sprintf y sus variantes, y new o delete a mano. Usá std::vector, std::string, std::string_view, std::array, gsl::span y std::unique_ptr con std::make_unique.
- Solo funciones de Windows que existen en Windows XP SP3 (en la clásica _WIN32_WINNT es 0x0501). Lo de Windows más nuevo se carga con GetProcAddress y tiene alternativa.
- Solo la biblioteca estándar y las bibliotecas que ya incluyen los archivos de contexto (GSL, Mbed TLS, SQLite, ImGui y las demás de third_party/). No agregues bibliotecas ni #include de cosas que no existen en el proyecto.
- Cifrado y números aleatorios: solo con Mbed TLS como ya lo usa el proyecto; nunca algoritmos propios.
- Datos de red: todo mensaje pasa por el lector de src/common/protocol, que valida cada longitud antes de copiar. Campos de tamaño fijo, little-endian, texto en UTF-8; nunca structs tal como están en memoria.
- Textos visibles para la persona que usa el programa: nunca escritos en el código; salen de lang/ con las funciones de texto que ya usan los archivos de contexto.
- Sin comentarios nuevos (ni // ni /* */). Lo que ya existía y el pedido no manda cambiar queda exactamente igual, comentarios incluidos.
- Estilo del proyecto: sangría de 2 espacios, sin tabulaciones, nombres en español con guion bajo, todo dentro de namespace ventrik, #pragma once en los .h.
- Lo que el pedido dice que existe, existe con esa firma exacta. No inventes funciones, parámetros, archivos ni APIs que el pedido o el contexto no muestran. No agregues funcionalidades que no se piden. Respetá exactamente los nombres pedidos.
- Si el pedido modifica un archivo existente, devolvé el archivo entero, con todo lo que no cambia exactamente igual.
- Devolvé el archivo completo pedido en un único bloque de código, sin explicaciones fuera del bloque."""

REPEDIDO = ("\n\nTU RESPUESTA ANTERIOR NO TRAJO EL ARCHIVO. En esta etapa no se revisa: se devuelve el archivo "
            "completo, corregido si hace falta, en un único bloque de código y sin explicaciones fuera del bloque.")


class ComboError(Exception):
    pass


class ComboUnavailable(ComboError):
    pass


def oauth_providers() -> set[str]:
    names: set[str] = set()
    for entry in REGISTRY.glob("*/index.ts"):
        text = entry.read_text(encoding="utf-8", errors="replace")
        auth = re.search(r'authType:\s*"([^"]+)"', text)
        if auth and auth.group(1) == "oauth":
            for field in ("id", "alias"):
                found = re.search(rf'^\s*{field}:\s*"([^"]+)"', text, re.MULTILINE)
                if found:
                    names.add(found.group(1))
    return names


OAUTH_PROVIDERS = oauth_providers()


def combo_de(stage: str) -> str:
    return combo_del_paso(stage, CICLO, COMBOS)


def post(stage: str, messages: list[dict], model: str | None = None, max_tokens: int = MAX_TOKENS,
         timeout: int = TIMEOUT_S, intentos: int = 2) -> tuple[dict, Message]:
    payload = {"model": model or combo_de(stage), "messages": messages, "stream": False, "max_tokens": max_tokens}
    last_error = ""
    for attempt in range(1, intentos + 1):
        quedan = attempt < intentos
        request = urllib.request.Request(URL, data=json.dumps(payload).encode("utf-8"), headers=HEADERS)
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return json.loads(response.read()), response.headers
        except urllib.error.HTTPError as error:
            body = error.read()
            detail = body[:300]
            last_error = f"HTTP {error.code}: {detail!r}"
            log_error(stage, f"HTTP {error.code} (intento {attempt})", body[:2000].decode("utf-8", "replace"),
                      error.headers.get("X-OmniRoute-Provider"), error.headers.get("X-OmniRoute-Model"))
            if error.code == 400 and b"max_tokens" in detail and "max_tokens" in payload and quedan:
                del payload["max_tokens"]
                continue
            if error.code in (429, 500, 502, 503, 504):
                if quedan:
                    time.sleep(10)
                    continue
                raise ComboUnavailable(last_error) from None
            raise ComboError(last_error) from None
        except (urllib.error.URLError, TimeoutError) as error:
            last_error = f"{type(error).__name__}: {error}"
            log_error(stage, f"transporte (intento {attempt})", last_error)
            if quedan:
                time.sleep(10)
                continue
            raise ComboUnavailable(last_error) from None
    raise ComboError(last_error)


def verificar_proveedor(provider: str | None, model: str) -> None:
    if provider is None:
        raise ComboError("OmniRoute no informó X-OmniRoute-Provider: no se puede verificar la regla de OAuth")
    if provider in OAUTH_PROVIDERS:
        raise ComboError(f"el combo respondió con {provider}/{model}: conexión OAuth de suscripción, "
                         "prohibida como destino; sacala del combo en OmniRoute")
    if "claude" in model.lower() and provider != ANTHROPIC_API:
        raise ComboError(f"el combo respondió con {provider}/{model}: un modelo Claude solo se acepta por "
                         f"el proveedor {ANTHROPIC_API} (API con clave del usuario)")


def call_combo(stage: str, prompt: str, modelo: str | None = None) -> tuple[str, dict]:
    presupuesto = None if modelo else presupuesto_pc(stage, prompt)
    if presupuesto is not None:
        resultado = intentar_pc(stage, prompt, presupuesto, post=post, verificar_proveedor=verificar_proveedor,
                                log_error=log_error, errores=(ComboError,))
        if resultado is not None:
            return resultado
    messages = [{"role": "user", "content": prompt}]
    started = time.monotonic()
    content, served, usage = "", [], {"prompt_tokens": 0, "completion_tokens": 0}
    data: dict = {}
    for part in range(1 + MAX_CONTINUATIONS):
        data, headers = post(stage, messages, model=modelo)
        choice = (data.get("choices") or [{}])[0]
        chunk = (choice.get("message") or {}).get("content") or ""
        if part > 0:
            chunk = THINK_BLOCK.sub("", chunk)
        content += chunk
        served.append({"model": headers.get("X-OmniRoute-Model") or data.get("model"),
                       "provider": headers.get("X-OmniRoute-Provider"),
                       "decision": headers.get("X-OmniRoute-Decision"),
                       "finish_reason": choice.get("finish_reason")})
        for key in usage:
            usage[key] += (data.get("usage") or {}).get(key) or 0
        provider, model = served[-1]["provider"], str(served[-1]["model"] or "")
        if data.get("error") is not None:
            log_error(stage, "cuerpo con error", json.dumps(data.get("error"), ensure_ascii=False), provider, model)
        if choice.get("finish_reason") not in (None, "stop", "length"):
            log_error(stage, f"finish_reason {choice.get('finish_reason')}", chunk[:1000], provider, model)
        verificar_proveedor(provider, model)
        if choice.get("finish_reason") != "length" or part == MAX_CONTINUATIONS:
            break
        messages += [{"role": "assistant", "content": chunk},
                     {"role": "user", "content": "Tu respuesta se cortó por largo. Continuá exactamente desde el "
                                                 "último carácter, sin repetir nada y sin explicaciones."}]
    if not content.strip():
        log_error(stage, "respuesta vacía", json.dumps(data, ensure_ascii=False)[:2000],
                  served[-1]["provider"], served[-1]["model"])
        raise ComboUnavailable("respuesta vacía")
    meta = {
        "combo": modelo or combo_de(stage),
        "model": served[0]["model"],
        "provider": served[0]["provider"],
        "decision": served[0]["decision"],
        "parts": served,
        "usage": usage,
        "latency_s": round(time.monotonic() - started, 1),
        "chars_in": len(prompt),
        "chars_out": len(content),
    }
    return content, meta


def extract_code(text: str) -> str | None:
    blocks = CODE_BLOCK.findall(text)
    return max(blocks, key=len) if blocks else None


def en_git(rel: str) -> bool:
    hecho = subprocess.run(["git", "--literal-pathspecs", "ls-files", "--error-unmatch", "--", rel], cwd=ROOT,
                           capture_output=True, check=False)
    return hecho.returncode == 0


def motivo_privado(path: Path) -> str | None:
    try:
        rel = path.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return f"{path} está fuera del proyecto"
    if rel.lower().startswith(CARPETAS_PRIVADAS) or "servidor_de_prueba" in rel.lower():
        return f"{rel} está en una carpeta local que no está en GitHub"
    if path.suffix.lower() in EXTENSIONES_PRIVADAS:
        return f"{rel} es un archivo de datos (claves, bases, registros o respaldos)"
    if not en_git(rel) and not rel.startswith(CARPETAS_NUEVAS):
        return f"{rel} no está en git (no es público); solo se aceptan archivos nuevos en pedidos/ o tests/"
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as error:
        return f"{rel} no se pudo leer como texto UTF-8 ({error})"
    if "PRIVATE KEY" in text:
        return f"{rel} contiene una clave privada"
    return None


def context_block(paths: list[Path], salida: str) -> str:
    destino = destino_valido(salida)
    resueltos = [p.resolve() for p in paths]
    parts = []
    if destino.is_file() and destino not in resueltos:
        resueltos.insert(0, destino)
    for path in resueltos:
        motivo = motivo_privado(path)
        if motivo:
            raise SystemExit(f"ERROR: {motivo}; no se envía a los combos")
        rel = path.relative_to(ROOT).as_posix()
        titulo = (f"ARCHIVO ACTUAL DE {rel} (es el que hay que devolver entero, con los cambios del pedido)"
                  if path == destino else f"ARCHIVO DE CONTEXTO (no lo modifiques): {rel}")
        parts.append(f"{titulo}\n```\n{path.read_text(encoding='utf-8')}\n```")
    return "\n\n".join(parts)


def error_puntual(log: str, limite: int = LOG_TAIL) -> str:
    if len(log) <= LOG_CORTO:
        return log
    lineas: list[str] = []
    for linea in log.splitlines():
        limpia = re.sub(r"\s*\[[^\]]*\.vcxproj\]\s*$", "", linea.rstrip())[:LINEA_LARGA]
        if LINEA_DE_ERROR.search(limpia) and limpia not in lineas:
            lineas.append(limpia)
    if not lineas:
        return log[-limite:]
    texto = "\n".join(lineas)
    return texto if len(texto) <= limite else texto[:limite] + "\n…(recortado)"


def tope_de_lineas(codigo: str, original: str | None, maximo: int) -> str | None:
    nuevas = codigo.splitlines()
    if original is None:
        cantidad = len(nuevas)
    else:
        cambios = difflib.SequenceMatcher(None, original.splitlines(), nuevas, autojunk=False).get_opcodes()
        cantidad = sum(j2 - j1 for tag, _, _, j1, j2 in cambios if tag in ("replace", "insert"))
    if maximo <= 0 or cantidad <= maximo:
        return None
    return (f"TOPE DE LÍNEAS: escribiste {cantidad} líneas nuevas o cambiadas y el tope es {maximo}. Acortalo sin "
            "cambiar lo que el pedido fija: sacá repeticiones, líneas vacías de más y todo lo que el pedido no pide.")


def log_error(stage: str, kind: str, detail: str, provider: str | None = None, model: str | None = None) -> None:
    header = (f"===== {dt.datetime.now().isoformat(timespec='seconds')} · corrida {CONTEXTO['corrida']} · "
              f"{CONTEXTO['ciclo']} · {stage} · {kind} · proveedor {provider} · modelo {model} · "
              f"pedido {CONTEXTO['pedido']}")
    RUNS.mkdir(parents=True, exist_ok=True)
    with open(ERRORES, "a", encoding="utf-8") as handle:
        handle.write(f"{header}\n{detail.rstrip()[:2000]}\n\n")


def main() -> int:
    global CICLO
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser()
    parser.add_argument("--pedido", required=True, type=Path)
    parser.add_argument("--salida", required=True)
    parser.add_argument("--prueba", required=True, help="filtro de doctest para ventrik_pruebas.exe --test-case=")
    parser.add_argument("--contexto", nargs="*", type=Path, default=[])
    parser.add_argument("--versiones", nargs="+", choices=VERSIONES, default=list(VERSIONES))
    parser.add_argument("--objetivo", nargs="*", default=[], help="objetivos de cmake; sin esto se compila todo")
    parser.add_argument("--max-correcciones", type=int, default=3)
    parser.add_argument("--max-lineas", type=int, default=MAX_LINEAS, help="tope de líneas del archivo; 0 = sin tope")
    parser.add_argument("--modelo-final", default=MODELO_FINAL,
                        help="modelo de OmniRoute para la última corrección (solo proveedor anthropic); off = sin ella")
    parser.add_argument("--sin-refinador", action="store_true",
                        help="saltear el refinador; los hallazgos del auditor vuelven al generador")
    args = parser.parse_args()
    salida = Path(args.salida).as_posix()
    try:
        destino_valido(salida)
    except ValueError as error:
        parser.error(str(error))
    with candado():
        motivo = motivo_privado(args.pedido)
        if motivo:
            raise SystemExit(f"ERROR: {motivo}; no se envía a los combos")
        pedido = args.pedido.read_text(encoding="utf-8")
        contexto = sin_raiz(context_block(args.contexto, salida))
        run_id = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
        run_dir = RUNS / run_id
        run_dir.mkdir(parents=True)
        CONTEXTO.update(corrida=run_id, pedido=args.pedido.as_posix())
        manifest = {"run_id": run_id, "pedido": args.pedido.as_posix(), "salida": salida, "prueba": args.prueba,
                    "versiones": args.versiones, "objetivos": args.objetivo, "contexto": [
                        p.as_posix() for p in args.contexto], "max_correcciones": args.max_correcciones,
                    "max_lineas": args.max_lineas, "modelo_final": args.modelo_final, "etapas": [], "ciclos": []}
        inicio_corrida = time.monotonic()

        def guardar_manifest() -> None:
            manifest["duracion_s"] = round(time.monotonic() - inicio_corrida, 1)
            (run_dir / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2),
                                                   encoding="utf-8")

        def save(cycle_dir: Path, stage: str, prompt: str, answer: str, meta: dict) -> None:
            (cycle_dir / f"{stage}_prompt.txt").write_text(prompt, encoding="utf-8")
            (cycle_dir / f"{stage}_respuesta.txt").write_text(answer, encoding="utf-8")
            manifest["etapas"].append({"ciclo": cycle_dir.name, "etapa": stage, **meta})
            guardar_manifest()

        def ask_code(cycle_dir: Path, stage: str, prompt: str, modelo: str | None = None) -> str:
            answer, meta = call_combo(stage, prompt, modelo)
            save(cycle_dir, stage, prompt, answer, meta)
            code = extract_code(answer)
            if code is None:
                log_error(stage, "respuesta sin archivo", answer[:1000], meta.get("provider"), meta.get("model"))
                answer, meta = call_combo(stage, prompt + REPEDIDO, modelo)
                save(cycle_dir, f"{stage}_reintento", prompt + REPEDIDO, answer, meta)
                code = extract_code(answer)
            if code is None:
                raise ComboError(f"el {stage} no devolvió un bloque de código")
            return code

        previous_code, previous_log, passed, candidate = "", "", False, None
        previous_findings: str | None = None
        errores_previos: list[str] = []
        modelo_final = None if args.modelo_final.strip().lower() in ("", "off") else args.modelo_final.strip()
        ultima_correccion = args.max_correcciones + 1
        destino = destino_valido(salida)
        original = destino.read_text(encoding="utf-8").replace("\r\n", "\n") if destino.is_file() else None
        rapidas = [v for v in args.versiones if v == "moderna"] or list(args.versiones)
        resto = [v for v in args.versiones if v not in rapidas]
        for cycle in range(1, ultima_correccion + (2 if modelo_final else 1)):
            CICLO = cycle
            cycle_dir = run_dir / f"ciclo{cycle}"
            cycle_dir.mkdir()
            CONTEXTO["ciclo"] = cycle_dir.name
            tipo = "pasada" if cycle == 1 else "correccion" if cycle <= ultima_correccion else "opus"
            stage = "opus" if tipo == "opus" else "generador"
            try:
                prompt = f"{REGLAS}\n\nPEDIDO:\n{pedido}\n\n{contexto}"
                if tipo == "opus":
                    historia = "\n\n".join(f"--- después de la vuelta {numero} ---\n{texto}"
                                           for numero, texto in enumerate(errores_previos[:-1], start=1))
                    prompt += (f"\n\nARCHIVO ACTUAL (falló la verificación {len(errores_previos)} veces; otro "
                               f"modelo no pudo corregirlo):\n```\n{previous_code}\n```\n\n"
                               f"ERRORES DE LA ÚLTIMA VERIFICACIÓN:\n```\n{error_puntual(previous_log)}\n```\n\n"
                               + (f"ERRORES DE LAS VUELTAS ANTERIORES (para ver qué se repite):\n```\n"
                                  f"{historia[-LOG_TAIL:]}\n```\n\n" if historia else "")
                               + "Encontrá la causa raíz de estos errores contra el pedido y las pruebas del "
                               "contexto, y corregila sin cambiar lo que el pedido fija. Devolvé el archivo completo.")
                elif tipo == "correccion":
                    prompt += (f"\n\nARCHIVO ACTUAL (falló la verificación):\n```\n{previous_code}\n```\n\n"
                               f"ERRORES DE LA VERIFICACIÓN:\n```\n{error_puntual(previous_log)}\n```\n\n"
                               "Corregí solo lo que causa estos errores, sin cambiar lo que el pedido fija ni el "
                               "resto del archivo. Devolvé el archivo completo.")
                    if previous_findings is not None:
                        prompt += ("\n\nHALLAZGOS DE LA AUDITORÍA DE LA PASADA (aplicá solo los que expliquen "
                                   f"estos errores y no contradigan el pedido):\n{previous_findings}")
                        previous_findings = None
                final = ask_code(cycle_dir, stage, prompt, modelo_final if tipo == "opus" else None)
                if tipo == "pasada":
                    draft = final
                    stage = "auditor"
                    prompt = (f"{REGLAS}\n\nActuá como auditor de código C++. Revisá el código contra el pedido, "
                              "las reglas y las pruebas de aceptación del contexto. Listá solo errores reales: "
                              "incumplimientos del pedido o de las reglas, pruebas que fallarían, lo que no "
                              "compilaría con /W4 /WX en Visual Studio 2017 o 2022, errores de lógica, desbordes, "
                              "lecturas fuera de rango, recursos que quedan abiertos y problemas de seguridad. Para "
                              "cada uno: severidad (critical/high/medium/low), función o línea, evidencia y "
                              "corrección propuesta. Si no hay errores, escribí SIN HALLAZGOS y qué revisaste. No "
                              f"reescribas el archivo.\n\nPEDIDO:\n{pedido}\n\n{contexto}\n\nCÓDIGO:\n```\n{draft}\n```")
                    try:
                        findings, meta = call_combo(stage, prompt)
                        save(cycle_dir, stage, prompt, findings, meta)
                    except ComboUnavailable as error:
                        findings = f"SIN AUDITORÍA: el combo del auditor no respondió ({error})."
                        print(f"CICLO {cycle}: auditor no disponible; se sigue sin auditoría")

                    if args.sin_refinador:
                        previous_findings = findings
                    else:
                        stage = "refinador"
                        prompt = (f"{REGLAS}\n\nPEDIDO:\n{pedido}\n\n{contexto}\n\nBORRADOR:\n```\n{draft}\n```\n\n"
                                  f"HALLAZGOS DE LA AUDITORÍA:\n{findings}\n\nEscribí la versión final aplicando las "
                                  "correcciones que sean errores reales; si un hallazgo contradice el pedido o las "
                                  "reglas, ignoralo. Mantené nombres y firmas del pedido. Devolvé el archivo completo.")
                        final = ask_code(cycle_dir, stage, prompt)
            except ComboError as error:
                log_error(stage, "cadena cortada", str(error))
                manifest["ciclos"].append({"ciclo": cycle, "tipo": tipo, "estado": "cortado", "etapa": stage,
                                           "error": str(error)})
                guardar_manifest()
                print(f"CICLO {cycle} ({tipo}): CADENA CORTADA EN {stage.upper()}: {error}")
                break

            candidate = cycle_dir / Path(salida).name
            candidate.write_text(final, encoding="utf-8", newline="")
            inicio = time.monotonic()
            passed, log = verificar(final, salida, args.prueba, rapidas, args.objetivo)
            if passed and resto:
                passed, log_resto = verificar(final, salida, args.prueba, resto, args.objetivo)
                log += "\n" + log_resto
            exceso = tope_de_lineas(final, original, args.max_lineas)
            if exceso is not None:
                passed, log = False, f"{exceso}\n{log}"
            (cycle_dir / "verificacion.log").write_text(log, encoding="utf-8")
            (cycle_dir / "error_puntual.txt").write_text("" if passed else error_puntual(log), encoding="utf-8")
            manifest["ciclos"].append({"ciclo": cycle, "tipo": tipo, "estado": "passed" if passed else "failed",
                                       "verificacion_s": round(time.monotonic() - inicio, 1)})
            guardar_manifest()
            if passed:
                break
            previous_code, previous_log = final, log
            errores_previos.append(error_puntual(log, limite=LOG_CORTO))
            if cycle < ultima_correccion:
                print(f"CICLO {cycle} ({tipo}): no pasa; el error puntual vuelve al generador", flush=True)
            elif cycle == ultima_correccion and modelo_final:
                print(f"CICLO {cycle} ({tipo}): no pasa; el archivo y el error van a {modelo_final}", flush=True)

    print(f"Corrida {run_id} -> {run_dir.relative_to(ROOT).as_posix()} ({manifest['duracion_s']} s)")
    for item in manifest["etapas"]:
        usage = item.get("usage") or {}
        print(f"  {item['ciclo']} {item['etapa']:<10} {item.get('combo')} -> {item.get('provider')}/"
              f"{item.get('model')} {item['latency_s']}s tokens in={usage.get('prompt_tokens')} "
              f"out={usage.get('completion_tokens')}")
    for item in manifest["ciclos"]:
        extra = f" ({item['error']})" if "error" in item else f" (verificación {item.get('verificacion_s')} s)"
        print(f"  ciclo{item['ciclo']} ({item.get('tipo')}): {item['estado']}{extra}")
    if not OAUTH_PROVIDERS:
        print(f"AVISO: no se pudo leer el registro de proveedores de OmniRoute en {REGISTRY}; "
              "no se verificó la regla de conexiones OAuth")
    if passed and candidate is not None:
        print(f"PASA. Candidato: {candidate.relative_to(ROOT).as_posix()} (no está en {salida}; "
              f"entra con python tools/promover.py --corrida {run_id})")
        return 0
    print("NO PASA tras la pasada, las correcciones" + (f" y {modelo_final}" if modelo_final else "")
          + ". Último error: "
          + (f"{(candidate.parent / 'error_puntual.txt').relative_to(ROOT).as_posix()}" if candidate else
             "(sin candidato)"))
    if modelo_final and any(item.get("tipo") == "opus" for item in manifest["ciclos"]):
        print("LO ESCRIBE CLAUDE A MANO y lo anota en docs/estado.md (regla de CLAUDE.md)")
    return 1


if __name__ == "__main__":
    sys.exit(main())
