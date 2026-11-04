"""hook PreToolUse – bloquea escrituras en carpetas protegidas del proyecto.

Lee por stdin un JSON con la información del evento, determina si la herramienta
o el comando intentan escribir dentro de ``src`` o ``build/combo_runs`` (también en las otras copias
del proyecto: la principal y sus .claude/worktrees) y,
en caso afirmativo, deniega la operación indicando el camino correcto mediante
``combo_cycle`` y ``promover``.  En caso afirmativo, no produce salida alguna.
"""

import json
import os
import re
import shlex
import sys
from pathlib import Path

# Mensaje a incluir en todas las razones de bloqueo.
_CAMINO_CORRECTO: str = (
    "El código de src/ solo se escribe generando combos con "
    "python tools/combo_cycle.py --pedido pedidos/X.md --salida src/RUTA "
    "--prueba FILTRO --contexto tests/prueba_X.cpp y luego promoviendo con "
    "python tools/promover.py --corrida ID (docs/combos.md)."
)

def _obtener_raiz() -> Path:
    """Devuelve la raíz del proyecto según las reglas del pedido."""
    env = os.getenv("CLAUDE_PROJECT_DIR")
    if env and env.strip():
        return Path(env).expanduser().resolve()
    return Path(__file__).resolve().parents[2]

def _rutas_protegidas(raiz: Path) -> list[str]:
    """Lista de rutas protegidas normalizadas (case‑insensitive)."""
    principal = raiz.parents[2] if raiz.parent.name.lower() == "worktrees" and raiz.parent.parent.name.lower() == ".claude" else raiz
    copias = [principal, *(p for p in (principal / ".claude" / "worktrees").glob("*") if p.is_dir())]
    prot = [p for c in copias for p in (c / "src", c / "build" / "combo_runs")]
    return [os.path.normcase(str(p.resolve(strict=False))) for p in prot]

def normalizar(ruta: str, base: Path) -> str:
    """Normaliza una ruta según las reglas del proyecto.

    - saca comillas exteriores.
    - convierte rutas Git Bash /c/x y similares.
    - si es relativa, la une con base.
    - devuelve una ruta normalizada, sin resolver a disco.
    """
    s = ruta.strip()
    if len(s) >= 2 and s[0] == s[-1] and s[0] in ("'", '"'):
        s = s[1:-1]

    # git bash /c/x -> C:/x
    m = re.match(r"^/([a-zA-Z])(/|$)", s)
    if m:
        s = f"{m.group(1).upper()}:/{s[3:]}"

    if not os.path.isabs(s) and not re.match(r"^[a-zA-Z]:", s):
        s = str(base / s)

    return os.path.normcase(str(Path(s).resolve(strict=False)))

def protegida(ruta_norm: str, protegidas: list[str]) -> bool:
    """True si la ruta está dentro de alguna carpeta protegida."""
    return any(ruta_norm == prot or ruta_norm.startswith(prot + os.sep) for prot in protegidas)

def _segmentos(comando: str) -> list[str]:
    """Divide un comando en segmentos por ; && || | y saltos de línea fuera de comillas."""
    segs: list[str] = []
    buf: list[str] = []
    in_single, in_double = False, False

    i = 0
    while i < len(comando):
        c = comando[i]
        if c == "'" and not in_double:
            in_single = not in_single
            buf.append(c)
            i += 1
            continue
        if c == '"' and not in_single:
            in_double = not in_double
            buf.append(c)
            i += 1
            continue

        if not in_single and not in_double:
            if c == "\n":
                if buf:
                    segs.append("".join(buf))
                    buf = []
                i += 1
                continue
            if comando.startswith("&&", i) or comando.startswith("||", i):
                if buf:
                    segs.append("".join(buf))
                    buf = []
                i += 2
                continue
            if c == ";" or (c == "&" and comando[i - 1:i] != ">" and comando[i + 1:i + 2] != ">"):
                if buf:
                    segs.append("".join(buf))
                    buf = []
                i += 1
                continue
            if comando.startswith("|", i):
                if buf:
                    segs.append("".join(buf))
                    buf = []
                i += 1
                continue

        buf.append(c)
        i += 1

    if buf:
        segs.append("".join(buf))
    return segs

def _es_exento_script(tokens: list[str], cwd: Path, protegidas: list[str]) -> bool:
    """True si el segmento solo ejecuta con Python el tools/combo_cycle.py o tools/promover.py de una copia del proyecto."""
    if not tokens or _obtener_nombre_exe(tokens[0]) not in {"python", "python3", "py"}:
        return False
    if any(t == "&" or ">" in t or "<" in t or "$(" in t or "`" in t for t in tokens):
        return False
    permitidos = {
        os.path.normcase(os.path.join(os.path.dirname(p), "tools", n))
        for p in protegidas
        if os.path.basename(p) == "src"
        for n in ("combo_cycle.py", "promover.py")
    }
    for t in tokens[1:]:
        if t in ("-c", "-m") or t.startswith(("-c", "-m")):
            return False
        if t.startswith("-"):
            continue
        return normalizar(t, cwd) in permitidos
    return False

def _obtener_nombre_exe(token: str) -> str:
    """Extrae el nombre base del ejecutable sin extensión ni ruta."""
    b = os.path.basename(token).lower()
    name, _ = os.path.splitext(b)
    return name

_ETIQUETAS_LECTURA: set = {
    "cat",
    "grep",
    "ruff",
    "pytest",
    "find",
    "type",
    "Get-Content",
    "Get-ChildItem",
    "gci",
    "gc",
    "measure-object",
}

def _contiene_ruta_protegida(texto: str, cwd: Path, protegidas: list[str]) -> bool:
    """Comprueba si alguna ruta encontrada en el texto queda dentro de protegidas.

    Busca fragmentos tipo ruta usando regex para capturar también rutas dentro de
    comillas anidadas o en código Python.
    """
    # Primero intentar con shlex para respetar comillas
    try:
        tokens = shlex.split(texto, posix=True)
    except ValueError:
        # Si shlex falla (ej: heredoc con comillas sin cerrar), usar split()
        tokens = texto.split()

    for t in tokens:
        if (t.startswith("'") and t.endswith("'")) or (t.startswith('"') and t.endswith('"')):
            t = t[1:-1]
        norm = normalizar(t, cwd)
        if protegida(norm, protegidas):
            return True

    # También buscar con regex para capturar rutas dentro de strings anidados
    # Ej: python -c "open('src/pkg/a.py','w')"
    patron_rutas = re.compile(r"[^\s'\"()]+")
    for match in patron_rutas.finditer(texto):
        fragmento = match.group(0)
        # Sacar comillas exteriores si las tiene
        if len(fragmento) >= 2 and fragmento[0] == fragmento[-1] and fragmento[0] in ("'", '"'):
            fragmento = fragmento[1:-1]
        norm = normalizar(fragmento, cwd)
        if protegida(norm, protegidas):
            return True

    return False

def _es_escritura_python(codigo: str) -> bool:
    """Detecta patrones de escritura en código Python (simple)."""
    patrones = [
        r"\bopen\s*\([^)]*,\s*['\"](?:w|a|x|\+|w[+\s]|a[+\s]|x[+\s])['\"]",
        r"\.write_text\s*\(",
        r"\.write_bytes\s*\(",
        r"\bshutil\.copy\b",
        r"\bshutil\.move\b",
        r"\bos\.replace\s*\(",
        r"\bos\.rename\s*\(",
    ]
    return any(re.search(p, codigo) for p in patrones)

def _motivo_archivo(
    tool: str, tool_input: dict, base: Path, protegidas: list[str]
) -> str | None:
    """Evalúa herramientas de archivo y devuelve motivo de bloqueo o None."""
    if tool in ("Write", "Edit", "MultiEdit"):
        fp = tool_input.get("file_path")
        if not fp:
            return f"El {tool} no incluye file_path. {_CAMINO_CORRECTO}"
        if protegida(normalizar(fp, base), protegidas):
            return f"Intento de {tool} en ruta protegida '{fp}'. {_CAMINO_CORRECTO}"
    elif tool == "NotebookEdit":
        fp = tool_input.get("notebook_path")
        if not fp:
            return f"NotebookEdit no incluye notebook_path. {_CAMINO_CORRECTO}"
        if protegida(normalizar(fp, base), protegidas):
            return f"Intento de NotebookEdit en ruta protegida '{fp}'. {_CAMINO_CORRECTO}"
    return None

def _motivo_bash(
    comando: str, base: Path, protegidas: list[str]
) -> str | None:
    """Analiza un comando Bash/PowerShell y devuelve motivo de bloqueo o None."""
    segs = _segmentos(comando)
    cwd = base

    for seg in segs:
        seg = seg.strip()
        if not seg:
            continue

        # Normalizar barras en Windows antes de shlex (para rutas con \)
        seg_norm = seg.replace("\\", "/")
        try:
            toks = shlex.split(seg_norm, posix=True)
        except ValueError:
            # Si shlex falla (ej: heredoc con comillas sin cerrar), usar split()
            toks = seg_norm.split()
        if not toks:
            continue

        # Scripts exentos
        if _es_exento_script(toks, cwd, protegidas):
            continue

        exe = _obtener_nombre_exe(toks[0])

        # CD u otros cambios de directorio
        if exe in ("cd", "pushd", "set-location", "sl"):
            if len(toks) > 1 and toks[1] not in ("-", "--"):
                cwd = Path(normalizar(toks[1], cwd))
            continue

        # ------------------------------------------
        # Redirecciones
        red_ops = [">>", ">>", "1>", "2>", "&>", "*>", ">|", ">"]
        i = 0
        while i < len(toks):
            tok = toks[i]
            matched = False
            for op in red_ops:
                if tok == op:
                    if i + 1 < len(toks):
                        dest = toks[i + 1]
                        if not dest.startswith("&") and dest.lower() not in (
                            "/dev/null",
                            "$null",
                            "nul",
                        ) and protegida(normalizar(dest, cwd), protegidas):
                            return f"Redirección a ruta protegida '{dest}'. {_CAMINO_CORRECTO}"
                    i += 1
                    matched = True
                    break
                if tok.startswith(op):
                    dest = tok[len(op):]
                    if dest and not dest.startswith("&") and dest.lower() not in (
                        "/dev/null",
                        "$null",
                        "nul",
                    ) and protegida(normalizar(dest, cwd), protegidas):
                        return f"Redirección a ruta protegida '{dest}'. {_CAMINO_CORRECTO}"
                    matched = True
                    break
            if matched:
                i += 1
                continue
            i += 1

        # Lectura de archivos (después de revisar redirecciones)
        if exe in _ETIQUETAS_LECTURA:
            continue

        # ------------------------------------------
        # cp, mv, instal..., rsync, copy, move
        if exe in ("cp", "mv", "install", "rsync", "copy", "move"):
            dest = None
            args = toks[1:]
            for j, a in enumerate(args):
                if a in ("-t", "--target-directory") and j + 1 < len(args):
                    dest = args[j + 1]
                    break
            if not dest:
                for a in reversed(args):
                    if not a.startswith("-"):
                        dest = a
                        break
            if dest and protegida(normalizar(dest, cwd), protegidas):
                return f"{exe.capitalize()} con destino protegido '{dest}'. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # git mv
        if exe == "git" and len(toks) > 2 and toks[1].lower() == "mv":
            non_flags = [a for a in toks[2:] if not a.startswith("-")]
            if len(non_flags) >= 2:
                dest = non_flags[1]
                if protegida(normalizar(dest, cwd), protegidas):
                    return f"git mv con destino protegido '{dest}'. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # dd
        if exe == "dd":
            for a in toks[1:]:
                if a.startswith("of="):
                    r = a[3:]
                    if protegida(normalizar(r, cwd), protegidas):
                        return f"dd con of en ruta protegida '{r}'. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # touch, tee
        if exe in ("touch", "tee"):
            for a in toks[1:]:
                if a.startswith("-"):
                    continue
                if protegida(normalizar(a, cwd), protegidas):
                    return f"{exe} con ruta protegida '{a}'. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # sed / perl in-place
        if exe in ("sed", "perl"):
            args = toks[1:]
            for j, a in enumerate(args):
                if a == "-i" or (a.startswith("-i") and len(a) > 2):
                    for k in range(j + 1, len(args)):
                        if args[k].startswith("-"):
                            continue
                        if protegida(normalizar(args[k], cwd), protegidas):
                            return f"{exe} con -i en ruta protegida '{args[k]}'. {_CAMINO_CORRECTO}"
                    break
            continue

        # ------------------------------------------
        # patch
        if exe == "patch":
            if "--dry-run" not in toks:
                return f"patch bloqueado. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # git apply
        if exe == "git" and len(toks) > 1 and toks[1].lower() == "apply":
            allowed = {"--check", "--stat", "--numstat", "--summary", "--cached"}
            if not any(f in allowed for f in toks[2:]):
                return f"git apply bloqueado. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # .NET File
        if re.search(
            r"\[(?:IO\.File|System\.IO\.File)\]::\s*(?:Write|Append|Copy|Move|Create)",
            seg,
            re.IGNORECASE,
        ):
            if _contiene_ruta_protegida(seg, cwd, protegidas):
                return f".NET File bloqueado. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # Python -c o heredoc
        if exe in {"python", "python3", "py", "python.exe", "python3.exe", "py.exe"}:
            args = toks[1:]
            if "-c" in args:
                idx = args.index("-c")
                codigo = args[idx + 1] if idx + 1 < len(args) else ""
                if _es_escritura_python(codigo) and _contiene_ruta_protegida(codigo, cwd, protegidas):
                    return f"python escribe en ruta protegida. {_CAMINO_CORRECTO}"
            elif "-" in args:
                # heredoc: verificar el comando completo, no solo el segmento actual
                if _es_escritura_python(comando) and _contiene_ruta_protegida(comando, cwd, protegidas):
                    return f"python escribe en ruta protegida. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # PowerShell escrita
        ps_escritura = {
            "set-content",
            "sc",
            "out-file",
            "add-content",
            "ac",
            "new-item",
            "ni",
        }
        if exe in ps_escritura:
            params_ruta = {
                "-path",
                "-filepath",
                "-literalpath",
            }
            i = 1
            while i < len(toks):
                t = toks[i].lower()
                if t in params_ruta and i + 1 < len(toks):
                    r = toks[i + 1]
                    if protegida(normalizar(r, cwd), protegidas):
                        return f"{exe} con ruta protegida '{r}'. {_CAMINO_CORRECTO}"
                    i += 2
                elif not toks[i].startswith("-"):
                    if protegida(normalizar(toks[i], cwd), protegidas):
                        return f"{exe} con ruta protegida '{toks[i]}'. {_CAMINO_CORRECTO}"
                    i += 1
                else:
                    i += 1
            continue

        # ------------------------------------------
        # PowerShell Copy-Item, Move-Item, Rename-Item (solo destino importa)
        if exe in ("copy-item", "cpi", "move-item", "mi", "rename-item", "ren"):
            args = toks[1:]
            dest = None

            if exe in ("copy-item", "cpi", "move-item", "mi"):
                # El destino es el valor de -Destination o -Dest
                for j, a in enumerate(args):
                    if a.lower() in ("-destination", "-dest") and j + 1 < len(args):
                        dest = args[j + 1]
                        break
                # Si no hay, el último argumento que no empiece con - y no sea valor de -Path, -LiteralPath, -NewName
                if not dest:
                    for a in reversed(args):
                        if not a.startswith("-"):
                            dest = a
                            break
            elif exe in ("rename-item", "ren"):
                # El destino es -NewName, o el segundo argumento posicional
                for j, a in enumerate(args):
                    if a.lower() == "-newname" and j + 1 < len(args):
                        dest = args[j + 1]
                        break
                if not dest:
                    non_flags = [a for a in args if not a.startswith("-")]
                    if len(non_flags) >= 2:
                        # El segundo argumento posicional, resuelto contra la carpeta de la ruta de origen
                        orig = non_flags[0]
                        orig_dir = os.path.dirname(orig) or "."
                        dest = os.path.join(orig_dir, non_flags[1])

            if dest and protegida(normalizar(dest, cwd), protegidas):
                return f"{exe} con destino protegido '{dest}'. {_CAMINO_CORRECTO}"
            continue

        # ------------------------------------------
        # Otras .NET genéricas
        if re.search(r"\[System\.IO\.", seg, re.IGNORECASE):
            if _contiene_ruta_protegida(seg, cwd, protegidas):
                return f"System.IO bloqueado. {_CAMINO_CORRECTO}"
            continue

    return None

def _manejar_evento(
    evento: dict, raiz: Path, protegidas: list[str]
) -> str | None:
    """Devuelve la salida del hook (cadena vacía para permitir)."""
    tool = evento.get("tool_name", "")
    tool_input = evento.get("tool_input", {})
    cwd_s = evento.get("cwd")
    base = Path(cwd_s) if cwd_s else raiz

    if tool in ("Write", "Edit", "MultiEdit", "NotebookEdit"):
        motivo = _motivo_archivo(tool, tool_input, base, protegidas)
        if motivo:
            return json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": motivo,
                    }
                },
                ensure_ascii=False,
            )
        return ""

    if tool in ("Bash", "PowerShell"):
        comando = tool_input.get("command")
        if not comando:
            motivo = f"Comando vacío en herramienta {tool}. {_CAMINO_CORRECTO}"
            return json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": motivo,
                    }
                },
                ensure_ascii=False,
            )
        motivo = _motivo_bash(comando, base, protegidas)
        if motivo:
            return json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": motivo,
                    }
                },
                ensure_ascii=False,
            )
        return ""

    # Herramientas desconocidas se permiten
    return ""

def main() -> int:
    """Entrada del proceso."""
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        raw = sys.stdin.buffer.read().decode("utf-8")
    except Exception as e:
        sys.stdout.write(
            json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": f"Error al leer stdin: {e}. {_CAMINO_CORRECTO}",
                    }
                },
                ensure_ascii=False,
            )
            + "\n"
        )
        return 0

    if not raw.strip():
        sys.stdout.write(
            json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": "stdin vacío; no se pudo leer el evento PreToolUse. "
                        + _CAMINO_CORRECTO,
                    }
                },
                ensure_ascii=False,
            )
            + "\n"
        )
        return 0

    try:
        evento = json.loads(raw)
    except json.JSONDecodeError as e:
        sys.stdout.write(
            json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": f"JSON inválido recibido: {e}. {_CAMINO_CORRECTO}",
                    }
                },
                ensure_ascii=False,
            )
            + "\n"
        )
        return 0

    try:
        raiz = _obtener_raiz()
        protegidas = _rutas_protegidas(raiz)
        salida = _manejar_evento(evento, raiz, protegidas)
        if salida:
            sys.stdout.write(salida + "\n")
    except Exception as e:
        sys.stdout.write(
            json.dumps(
                {
                    "hookSpecificOutput": {
                        "hookEventName": "PreToolUse",
                        "permissionDecision": "deny",
                        "permissionDecisionReason": f"Error interno: {e}. {_CAMINO_CORRECTO}",
                    }
                },
                ensure_ascii=False,
            )
            + "\n"
        )
    return 0

if __name__ == "__main__":
    sys.exit(main())
