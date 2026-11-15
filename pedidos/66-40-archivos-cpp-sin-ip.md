# Pedido 66-40: `src/server/archivos.cpp`, no guardar la IP de la conexión abierta

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

La conexión de archivos puede llegar por el relay, así que su IP no sirve y nadie la lee.

1. En el lugar donde se arma cada `Abierta` nueva (`auto abierta = std::make_unique<Abierta>();` seguido de `abierta->id = id;` y `abierta->control = entregada.control;`), borrá solo la línea `abierta->ip = ip_de_tope(entregada.origen);`. Las demás líneas quedan iguales.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea; el campo en archivos.h se borra en otro pedido.
