"""Única vía para que un candidato de los combos entre a src/: reverifica, deja el archivo y lo anota.

Uso:
    python tools/promover.py --corrida AAAAMMDD-HHMMSS [--destino src/otro/archivo.cpp] [--dry-run]
Vuelve a revisar el estilo, compila las versiones y corre las pruebas de la corrida con el candidato en su
lugar. Si pasa, el candidato queda en src/ (copia atómica, SHA-256 comprobado) y se anota en
build/combo_runs/promociones.jsonl; si no, vuelve el original. --dry-run reverifica y deja el original.
Adaptado de tokensaver/scripts/promover.py (docs/flujo-combos-omniroute.md).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from combo_verificar import RUNS, VERSIONES, a_crlf, candado, destino_valido, verificar  # noqa: E402

ID_PATTERN = re.compile(r"^\d{8}-\d{6}$")


class PromocionError(Exception):
    pass


def promover(args: argparse.Namespace) -> int:
    if not ID_PATTERN.match(args.corrida):
        raise PromocionError(f"id de corrida inválido: {args.corrida!r}")
    run_dir = RUNS / args.corrida
    try:
        manifest = json.loads((run_dir / "manifest.json").read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise PromocionError(f"no se pudo leer {run_dir / 'manifest.json'}: {error}") from None
    if not isinstance(manifest, dict) or not isinstance(manifest.get("ciclos"), list):
        raise PromocionError("manifest.json no válido")
    aprobado = next((c for c in reversed(manifest["ciclos"]) if c.get("estado") == "passed"), None)
    if aprobado is None:
        raise PromocionError("la corrida no tiene ningún ciclo aprobado")
    salida = manifest["salida"]
    candidato = run_dir / f"ciclo{aprobado['ciclo']}" / Path(salida).name
    if not candidato.is_file():
        raise PromocionError(f"no está el candidato {candidato}")
    rel = Path(args.destino or salida).as_posix()
    try:
        destino = destino_valido(rel)
    except ValueError as error:
        raise PromocionError(str(error)) from None
    if destino.suffix.lower() != candidato.suffix.lower():
        raise PromocionError(f"la extensión de {rel} no coincide con la del candidato ({candidato.name})")
    versiones = [v for v in manifest.get("versiones") or VERSIONES if v in VERSIONES]
    texto = candidato.read_text(encoding="utf-8")

    with candado():
        ok, log = verificar(texto, rel, manifest["prueba"], versiones, manifest.get("objetivos") or [],
                            quedar=not args.dry_run)
        sha = hashlib.sha256(destino.read_bytes()).hexdigest() if destino.is_file() else ""
    (run_dir / "promocion.log").write_text(log, encoding="utf-8")
    if not ok:
        print(f"Reverificación fallida; {rel} quedó como estaba. Final del registro:\n"
              + "\n".join(log.splitlines()[-40:]), file=sys.stderr)
        return 1
    if args.dry_run:
        print(f"[dry-run] pasa la reverificación; se copiaría {candidato} -> {rel}")
        return 0
    if sha != hashlib.sha256(a_crlf(texto)).hexdigest():
        raise PromocionError(f"el SHA-256 de {rel} no coincide con el del candidato después de copiar")
    entrada = {
        "fecha": datetime.now().strftime("%Y-%m-%dT%H:%M:%S"),
        "corrida": args.corrida,
        "ciclo": aprobado["ciclo"],
        "destino": rel,
        "sha256": sha,
        "bytes": destino.stat().st_size,
    }
    with (RUNS / "promociones.jsonl").open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(entrada, ensure_ascii=False) + "\n")
    print(f"Corrida {args.corrida} -> {rel} (ciclo {aprobado['ciclo']}, versiones {' y '.join(versiones)})")
    return 0


def main(argv: list[str] | None = None) -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description="Promueve a src/ un candidato aprobado de una corrida de combos")
    parser.add_argument("--corrida", required=True)
    parser.add_argument("--destino", default=None)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    try:
        return promover(args)
    except PromocionError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
