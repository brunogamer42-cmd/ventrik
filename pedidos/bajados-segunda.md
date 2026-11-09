# Pedido: bajados.cpp, segunda corrida con borrador

Archivo nuevo: `src/client/bajados.cpp`. El borrador está en el contexto (`pedidos/bajados-borrador.cpp`) y cumple el pedido original (`pedidos/bajados.md`, también en el contexto).

## Qué pasó

En la corrida anterior el borrador pasó 9 de las 10 pruebas. La que falló ("El comprobador trabaja en otro hilo…", `listos.size()` daba 5 en lugar de 4) tenía un error propio: calculaba la huella de 48 MiB entre un pedido y el siguiente, así que el hilo ya había tomado el pedido repetido cuando llegaba. La prueba ya está corregida (arma los pedidos antes de pedirlos). El código del borrador estaba bien.

## Qué hacer

Devolvé el borrador **exactamente igual**, entero, sin cambiar ninguna línea.
