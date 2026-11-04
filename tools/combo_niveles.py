"""Combo de cada etapa del ciclo: nivel T2, T3 o T4 según la vuelta y grupo A, B o C según la etapa.

Con COMBO_NIVELES=off vuelve a los combos viejos (combo/generador, combo/auditor, combo/refinador).
Copiado de tokensaver/scripts/combo_niveles.py.
"""

import os

GRUPO_POR_ETAPA = {"generador": "A", "auditor": "B", "refinador": "C"}


def combo_para(stage: str, ciclo: int) -> str:
    if stage not in GRUPO_POR_ETAPA:
        raise ValueError(f"Etapa desconocida: {stage}")
    nivel = 2 if ciclo <= 1 else 3 if ciclo == 2 else 4
    return f"combo/T{nivel}-{GRUPO_POR_ETAPA[stage]}"


def niveles_activos() -> bool:
    return os.environ.get("COMBO_NIVELES", "").strip().lower() != "off"


def combo_del_paso(stage: str, ciclo: int, viejos: dict[str, str]) -> str:
    return combo_para(stage, ciclo) if niveles_activos() else viejos[stage]
