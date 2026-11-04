"""Desvío al modelo local (combo/T1) de los pedidos que entran en su contexto.

Si el pedido no entra, o combo/T1 falla, no termina con finish_reason "stop" o responde vacío,
se usa enseguida el combo del paso. COMBO_PC=off lo apaga. Copiado de tokensaver/scripts/combo_pc.py.
"""

import math
import os
import time
from collections.abc import Callable
from email.message import Message

PC_COMBO = "combo/T1"
PC_CONTEXTO = 4096
PC_MARGEN = 256
TIMEOUT_PC_S = 300
RESERVA_SALIDA_PC = {"generador": 2048, "refinador": 2048, "auditor": 1024}


def presupuesto_pc(stage: str, prompt: str) -> int | None:
    if os.environ.get("COMBO_PC", "").lower() == "off":
        return None
    tokens = math.ceil(len(prompt) / 3) + 16
    limite = PC_CONTEXTO - PC_MARGEN
    if tokens + RESERVA_SALIDA_PC.get(stage, 1024) > limite:
        return None
    return limite - tokens


def intentar_pc(
    stage: str,
    prompt: str,
    presupuesto: int,
    *,
    post: Callable[..., tuple[dict, Message]],
    verificar_proveedor: Callable[[str | None, str], None],
    log_error: Callable[..., None],
    errores: tuple[type[BaseException], ...],
) -> tuple[str, dict] | None:
    inicio = time.monotonic()
    try:
        data, headers = post(stage, [{"role": "user", "content": prompt}], model=PC_COMBO,
                             max_tokens=presupuesto, timeout=TIMEOUT_PC_S, intentos=1)
    except errores as error:
        log_error(stage, f"{PC_COMBO} no sirvió; se usa el combo del paso", str(error))
        return None
    choice = (data.get("choices") or [{}])[0]
    content = (choice.get("message") or {}).get("content") or ""
    finish = choice.get("finish_reason")
    provider = headers.get("X-OmniRoute-Provider")
    model = str(headers.get("X-OmniRoute-Model") or data.get("model") or "")
    verificar_proveedor(provider, model)
    if finish != "stop" or not content.strip():
        log_error(stage, f"{PC_COMBO} no sirvió (finish_reason {finish}, {len(content)} caracteres); "
                  "se usa el combo del paso", content[:1000], provider, model)
        return None
    decision = headers.get("X-OmniRoute-Decision")
    usage = data.get("usage") or {}
    meta = {
        "combo": PC_COMBO,
        "model": model,
        "provider": provider,
        "decision": decision,
        "parts": [{"model": model, "provider": provider, "decision": decision, "finish_reason": finish}],
        "usage": {"prompt_tokens": usage.get("prompt_tokens") or 0,
                  "completion_tokens": usage.get("completion_tokens") or 0},
        "latency_s": round(time.monotonic() - inicio, 1),
        "chars_in": len(prompt),
        "chars_out": len(content),
    }
    return content, meta
