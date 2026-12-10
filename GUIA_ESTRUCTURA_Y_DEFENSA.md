# Notas personales de revisión y arquitectura — Insectron

> **Guía privada de Lau. No incluir en el ZIP ni entregar junto con el proyecto.**
> Resume la estructura actual y las inconsistencias observadas; no es una lista de fallos confirmados de gameplay.

![Diagrama UML de la arquitectura y el flujo actual](./UML_LOGICA_INSECTRON.svg)

## 1. Cómo fluye el programa

```text
Main.cpp
  └─ crea Game con SceneMenu
       └─ Game::play(): eventos → escena activa → update → draw → mostrar cuadro
            └─ si la escena pide un cambio, Game reemplaza la escena al final del cuadro
```

El bucle principal se queda en `Game`; cada escena recibe eventos, se actualiza con el tiempo transcurrido y se dibuja. Así el menú, opciones y pantallas de juego usan el mismo ciclo sin que `Main.cpp` conozca sus detalles.

Flujos actuales:

- **Partida nueva:** menú → iniciales → presentación del nivel → `Match`.
- **Continuar partida:** menú → crea `Match` directamente con el estado guardado.
- **Pausa:** `Match` pausa/reanuda; al guardar y volver al menú serializa el estado usando `SaveGameStore`.
- **Fin de partida:** `Match` registra el puntaje con `ScoreManager` y cambia a la pantalla de mejores puntajes.
- **Opciones:** `SceneOptions` modifica ajustes en `Game`; `Game` los aplica al audio y guarda la configuración.

## 2. Módulos y responsabilidades

| Módulo | Qué hace actualmente |
|---|---|
| `Main.cpp` | Punto de entrada. Construye `Game` con el menú inicial e inicia el loop. |
| `Game.h/.cpp` | Crea y mantiene la ventana, procesa el loop, despacha eventos a la escena activa, coordina cambios de escena y conserva ajustes/configuración y datos generales de sesión. |
| `Scenes/Scene.h` | Interfaz abstracta común: `update` y `draw` son obligatorios; `handleEvent` tiene una implementación vacía por defecto. El polimorfismo permite que `Game` llame a la escena activa sin conocer su tipo concreto. |
| `Scenes/SceneMenu.*` | Menú: nueva partida, continuar, opciones y salir. |
| `Scenes/SceneOptions.*` | Interfaz de configuración: volumen, HUD, resolución y pantalla completa. |
| `Scenes/SceneInitials.*` | Recibe las iniciales antes de empezar una partida nueva. |
| `Scenes/SceneStageIntro.*` | Muestra la presentación del nivel y luego pasa al juego. |
| `Scenes/SceneHighScores.*` | Muestra los puntajes registrados. |
| `Match.h/.cpp` | Dirige la partida: estado, oleadas, aparición de enemigos, formaciones, colisiones, disparos, power-ups, pausa, guardado y fin de partida. También dibuja la partida. |
| `Entities/Entity.*` | Base común: sprite, movimiento, posición, hitbox, visibilidad, estado activo y límites del mundo. |
| `Entities/Player.*` | Movimiento del jugador, vidas, disparos y efectos temporales de power-ups. |
| `Entities/Enemy.*` | Enemigos y jefes: movimiento, resistencia, patrones de disparo y comportamientos especiales. |
| `Entities/Bullet.*` | Proyectiles y su movimiento. |
| `Entities/PowerUp.*` | Mejoras que caen, se recogen y modifican al jugador. |
| `FormationManager.*` | Elige y actualiza las coreografías de movimiento de los enemigos. |
| `Managers/AssetManager.*` | Busca texturas, las cachea y genera una textura de fallback si no encuentra el archivo. |
| `Managers/AudioManager.*` | Centraliza música, efectos, buffers y niveles de volumen. |
| `Managers/ScoreManager.*` | Lee, ordena y guarda la tabla de mejores puntajes. |
| `SaveGame.*` | Representa, valida, carga, guarda y elimina el estado de una partida. |
| `Resources/` | Fuente, imágenes y sonidos. |
| `Entregable/` | Ejecutable Windows, bibliotecas dinámicas y recursos para ejecutar el juego. |

### Explicación modular corta

La intención de la estructura es separar la coordinación de la aplicación (`Game`), las pantallas (`Scenes`), las reglas y el estado de una partida (`Match`), los objetos del juego (`Entities`) y los servicios reutilizables (`Managers`). `SaveGameStore` y los managers de puntajes/configuración se encargan de persistir datos. Es una separación real por responsabilidades, aunque no una arquitectura de dominio y gráficos completamente desacoplada.

## 3. POO y recursos que sí están presentes

- **Herencia:** entidades concretas derivan de `Entity`; pantallas concretas derivan de `Scene`.
- **Polimorfismo dinámico:** `Game` usa la interfaz `Scene` y llama a las implementaciones virtuales de la escena actual.
- **Composición:** `Match` mantiene al jugador, enemigos, balas, power-ups y el gestor de formaciones.
- **Memoria:** se usa `std::unique_ptr` para el jugador; las balas, enemigos y power-ups se almacenan por valor. El cambio de escenas todavía se gestiona con punteros crudos.
- **Persistencia:** `config.txt` es texto; la partida y los puntajes se guardan en formato binario en `partida_guardada.bin` y `scores.bin`. Si faltan, se importan respectivamente los archivos antiguos `partida_guardada.txt`/`savegame.txt` y `scores.txt`.
- **Recursos:** `AssetManager` cachea texturas; `AudioManager` concentra la reproducción de audio.

## 4. Inconsistencias y puntos de revisión observados

### A. La lógica de juego depende directamente de SFML

`Entity` guarda un `sf::Sprite`; `Player`, `Enemy` y otras clases usan tipos de SFML; `Match` posee texturas, fuentes y textos, recibe eventos de SFML y dibuja en `sf::RenderWindow`. Por eso la separación actual es modular por responsabilidad, pero el dominio no es independiente de la capa gráfica.

### B. Hay dos estados de puntaje

`Game` tiene `m_score`, `getScore()` y `addScore()`. El puntaje de la partida real, el HUD y el guardado se manejan en `Match::m_score`. En el código revisado no aparecen llamadas a `Game::getScore()` o `Game::addScore()`; `Game` también copia el puntaje guardado, mientras que `Match` vuelve a cargarlo desde `SavedGame`. Esto deja dos lugares que parecen representar el mismo dato, aunque el puntaje activo termina siendo el de `Match`.

### C. La propiedad de las escenas se administra manualmente

`Game` almacena `Scene*`, usa `new` al cambiar de pantalla y hace `delete` manualmente. `setScene()` asigna directamente a `m_nextScene`; si se solicitan varios cambios antes de procesar el primero, el puntero pendiente podría reemplazarse sin liberar la escena anterior. `m_nextScene` tampoco tiene propietario RAII explícito. Es una zona más frágil que el uso de `unique_ptr` que ya existe para jugador y balas.

### D. La carga de recursos depende del directorio de trabajo

Texturas, sonidos, fuente y archivos de datos se buscan con rutas relativas como `Resources/...`, `config.txt`, `scores.bin` y `partida_guardada.bin`; los archivos `.txt` antiguos son solo fuentes de migración. En `CMakeLists.txt` se copian los archivos de migración que existan y también `Nave.png` y la fuente, pero no toda la carpeta `Resources`. Si se ejecuta desde el directorio de compilación en vez de desde la raíz, las imágenes pueden activar el fallback y el audio puede no encontrarse. El paquete `Entregable` sí incluye los recursos; el resultado depende de desde dónde se ejecute.

### E. Falta el asset de power-up

`Match` solicita `powerup.png`, pero ese archivo no aparece en `Resources/` ni en `Entregable/Resources/`. `AssetManager` tiene fallback, por lo que puede seguir funcionando, pero el power-up no usa una imagen propia y muestra la textura generada/colorizada.

### F. `Nave.png` parece un recurso residual

`Nave.png` se copia desde CMake y aparece listado en el proyecto ZinjaI, pero no se encontraron referencias desde el código C++. El juego carga `player.png` para el jugador. Puede ser un archivo heredado o una imagen todavía no utilizada.

### G. Las configuraciones de build parecen usar modelos distintos de SFML

El proyecto ZinjaI define `SFML_STATIC` para configuraciones Windows, mientras que `Entregable` incluye DLLs de SFML, que corresponde a una distribución dinámica. Puede ser intencional que sean builds distintos, pero no conviene asumir que ambas configuraciones producen el mismo tipo de ejecutable sin verificarlo.

### H. Los archivos persistentes dependen también del directorio de trabajo

Al usar nombres relativos, `config.txt`, `scores.bin` y `partida_guardada.bin` pueden quedar en carpetas distintas según cómo se inicie el ejecutable. Ejecutar desde `Entregable` y desde la raíz puede producir configuraciones, puntajes o partidas guardadas separadas. Es importante al probar el juego y al explicar dónde se guardan los datos.

### I. Iniciar una partida nueva no elimina inmediatamente el guardado anterior

Cuando el menú inicia una partida nueva, desactiva `hasContinueAvailable()` en memoria, pero no llama a `clearSavedGame()`. Si ya había una partida guardada y se cierra el programa antes de sobrescribirla o terminar la partida nueva, el archivo antiguo puede volver a aparecer como opción de continuar al reiniciar.

### J. La eliminación de enemigos usa un límite fijo

En `Match::update()` se destruyen enemigos normales al superar `y = 650`, aunque la altura de ventana se puede configurar hasta 1080. En una pantalla alta, pueden desaparecer antes de llegar al borde inferior. Conviene compararlo con los límites dinámicos del mundo y confirmar si ese umbral fijo es intencional.

## 5. Qué no afirmar

- No afirmar que `Match` es solo lógica: hoy también dibuja y usa SFML.
- `Match` es la escena que gestiona y dibuja la partida; `SceneMatch` fue eliminado para evitar el envoltorio redundante.
- No afirmar que las entidades son independientes de la GUI: están acopladas a sprites y tipos SFML.
- No decir que los puntos anteriores necesariamente impiden jugar: varios son inconsistencias de diseño, recursos faltantes con fallback o riesgos de mantenimiento.

## 6. Validación

`git diff --check` pasó y la búsqueda estática no encontró referencias de código a `SceneMatch` ni a `unique_ptr<Bullet>`. No se pudo confirmar una compilación: CMake no está disponible en el entorno y CMake Tools no logró configurar el proyecto ni reportó diagnósticos. La carga, migración y escritura de los archivos binarios de puntajes y partidas quedan pendientes de validación ejecutando el juego.
