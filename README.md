# AClient

[![Release](https://img.shields.io/github/v/release/AgusClient/AClient?color=orange&logo=github)](https://github.com/AgusClient/AClient/releases/latest)
[![Descargas totales](https://img.shields.io/github/downloads/AgusClient/AClient/total)](https://somsubhra.github.io/github-release-stats/?username=AgusClient&repository=AClient)
[![Platform](https://img.shields.io/badge/Platform-Windows%20x64-blue?logo=windows)](https://github.com/AgusClient/AClient/releases/latest)
[![Base DDNet](https://img.shields.io/badge/Base-DDNet%2020.1-red)](https://ddnet.org)
[![License](https://img.shields.io/badge/License-Zlib%20%2F%20MIT-green)](license.txt)

**AClient** es un cliente competitivo y de alto rendimiento para **DDraceNetwork (DDNet)** y **Teeworlds**, diseñado sobre la base oficial de **DDNet 20.1** y **TClient** con foco en fluidez de control, optimización `O(1)` de CPU y red, analítica de carreras en tiempo real, audio integrado (Voice Chat + Music Share), herramientas de moderación y sincronización de recursos en la nube.

Se distribuye como ejecutable nativo **Windows 64 bits (`win64` / `x64`)** con renderizado Vulkan 1.1.0 / OpenGL, puente IPC de Rust, actualizador integrado en 1 clic y soporte completo de perfiles web.

---

## Tabla de Contenidos

- [Novedades y Arquitectura](#novedades-y-arquitectura)
- [Suite de Funcionalidades Principales](#suite-de-funcionalidades-principales)
  - [1. Motores Fast Input, Predicción y Snap Tap](#1-motores-fast-input-predicción-y-snap-tap)
  - [2. Voice Chat de Equipo y Salas Privadas](#2-voice-chat-de-equipo-y-salas-privadas)
  - [3. Music Player HUD y Música Compartida 1-a-1](#3-music-player-hud-y-música-compartida-1-a-1)
  - [4. RaceStats y Mini Statboard HUD en Vivo](#4-racestats-y-mini-statboard-hud-en-vivo)
  - [5. Perfiles de Jugador KoG y DDNet](#5-perfiles-de-jugador-kog-y-ddnet)
  - [6. Gameskins, Entities, Single Assets y Editor de Assets](#6-gameskins-entities-single-assets-y-editor-de-assets)
  - [7. Práctica Rápida (Fast Practice / Modo Fantasma)](#7-práctica-rápida-fast-practice--modo-fantasma)
  - [8. Visuales, Hitbox Real, Motion Blur y Fondos Multimedia](#8-visuales-hitbox-real-motion-blur-y-fondos-multimedia)
  - [9. HUD Modular, Keystrokes y Frametime](#9-hud-modular-keystrokes-y-frametime)
  - [10. Suite de Moderación y Auto-Preservación de Demos](#10-suite-de-moderación-y-auto-preservación-de-demos)
  - [11. Automatizaciones, Chat QoL, Amigos y Notificaciones AFK](#11-automatizaciones-chat-qol-amigos-y-notificaciones-afk)
  - [12. Traducción Automática, Binds Avanzados y Mini-Juegos](#12-traducción-automática-binds-avanzados-y-mini-juegos)
  - [13. FPS Booster y Optimizador Gráfico](#13-fps-booster-y-optimizador-gráfico)
  - [14. Relación de Aspecto Personalizada y Black Bars](#14-relación-de-aspecto-personalizada-y-black-bars)
- [Descarga, Instalación y Actualizador Integrado](#descarga-instalación-y-actualizador-integrado)
- [Guía Rápida de Comandos y Variables (cvars)](#guía-rápida-de-comandos-y-variables-cvars)
- [Compilación desde el Código Fuente](#compilación-desde-el-código-fuente)
- [Créditos y Licencia](#créditos-y-licencia)

---

## Novedades y Arquitectura

* **Optimización Global `O(1)` de CPU y Red:** Índices hash C++20 sin allocaciones por frame en Warlist, GameSkins, RaceStats, Music Player, Voice Chat y Trails; cero copias profundas de carátulas por frame y reducción drástica de tráfico de control.
* **Pipeline Híbrido C++ / Rust:** Integra rutinas en Rust para tareas auxiliares críticas, gestión de memoria segura e IPC sin penalizar el framerate.
* **Actualizador Integrado:** Comprueba nuevas versiones en GitHub Releases y actualiza `DDNet.exe` directamente desde **Ajustes → AClient** sin reinstalar tu carpeta ni perder configuraciones.
* **Consola F1 Limpia y Configs Sincronizables:** Supresión de spam innecesario en consola, perfiles de configuración compartibles y persistencia limpia de variables de AClient.

---

## Suite de Funcionalidades Principales

### 1. Motores Fast Input, Predicción y Snap Tap
AClient cuenta con **9 motores seleccionables** de compensación y predicción de entrada (`ac_inputs`) con selector personalizable de modos visibles:
* `0: Off` — Comportamiento vanilla estándar.
* `1: Fast` — Predicción por milisegundos (`ac_fast_input_amount`) con repredicción de gancho ante cambios bruscos de ángulo (`ac_fast_input_repredict_hook`).
* `2: Best` — Algoritmo con curva de suavizado dinámico (`ac_best_input_smoothing`), compensación de latencia adaptativa (`ac_best_input_latency_comp`) y perfiles de interpolación (lineal, cúbica y suave).
* `3: Saiko` — Motor estilo Saiko con ajuste granular por centésimas de tick (`ac_saiko_input_amount`).
* `4: Delta` — Interpolación basada en derivadas delta para movimientos continuos.
* `5: F` — Motor micro-tick de alta precisión (`ac_f_input_amount`).
* `6: Cloud` — Ajuste de amortiguación de fluctuaciones.
* `7: AClient` — Fórmula lineal dedicada con compensación de latencia e interpolación configurable.
* `8: aX30` — Motor con estabilización adaptativa de jitter (`ac_ax30_adaptive_jitter`), *lookahead* de trayectoria y filtro de seguridad perimetral (`ac_ax30_collision_clamp`).
* `9: aXv2` — Evolución de aX30 con compensación adaptativa por RTT real (`NETMSG_INPUTTIMING`), interpolación Hermite con velocidades y gancho sincronizado en subticks.

Además incluye:
* **Desacoplamiento Hook / Movimiento (`ac_input_split_hook_move`):** Permite usar un offset independiente para el gancho (`ac_tick_input_hook_amount` / `ac_fast_input_hook_amount`) y otro para A/D.
* **Predicción para Terceros (`ac_*_others`):** Predicción visual para otros jugadores con el filtro **Only When Frozen** (`ac_fast_input_others_only_frozen`).
* **Snap Tap (`bc_snap_tap` / `bc_snap_tap_delay`):** Prioridad de última tecla presionada (A/D) con soporte en subtick para Fast Input, delay configurable (`0–200 ms`) y **bloqueo automático** en servidores DDNet / DDraceNet / 0xF.

---

### 2. Voice Chat de Equipo y Salas Privadas
Comunicación de voz integrada directamente dentro del juego con baja latencia mediante **UDP + Opus**:
* **Modos de Activación (`ac_voice_mode`):** Push-to-Talk o detección por actividad de voz (**VAD**) con umbral configurable (`ac_voice_vad_threshold`).
* **Chat de Equipo y Salas Privadas:** Habla automáticamente con tu equipo (`ac_voice_only_team`) o crea/únete a salas privadas con amigos, invitando rápido a usuarios de AClient conectados en el mismo servidor.
* **Volumen por Jugador Persistente (`ac_voice_saved_volumes`):** Ajusta el volumen o mutea individualmente a cada compañero; la configuración se recuerda entre sesiones.
* **Control Total de Audio:** Selector de micrófono y dispositivo de salida, ganancia de micrófono (`ac_voice_mic_gain`), loopback de prueba (`ac_voice_loopback`) e indicador HUD de quién está hablando (`ac_voice_hud`).

---

### 3. Music Player HUD y Música Compartida 1-a-1
Reproductor tipo **Dynamic Island** en la parte superior central de la pantalla (port de BestClient ampliado):
* **Información en Vivo:** Muestra carátula del álbum, título, artista, color dinámico según portada (`bc_music_player_color_mode`), visualizador de barras personalizable (`bc_music_player_visualizer_*`) y **letras sincronizadas** (`bc_music_player_show_lyrics`).
* **Controles y Keybinds Multimedia:** Controles interactivos en ESC/chat y comandos bindeables desde **Ajustes → Controles → Varios** (`ac_music_prev`, `ac_music_playpause`, `ac_music_next`) con fallback automático a teclas multimedia de Windows.
* **Música Compartida 1-a-1 en Tiempo Real:** Invita a cualquier usuario de AClient en el servidor directamente desde el reproductor en **ESC** para escuchar música juntos en estéreo (Opus sobre UDP).
* **Control de Volumen Directo en ESC (`ac_music_share_volume`):** Al escuchar música compartida, aparece un **slider interactivo (0%–200%)**, botones `-`/`+`, soporte de rueda del ratón (`±5%`), auto-desmuteo y botones rápidos de `Mute` y `Salir`.

---

### 4. RaceStats y Mini Statboard HUD en Vivo
Seguimiento analítico en tiempo real de tu equipo durante cualquier mapa de DDNet o KoG:
* **Métricas Registradas:** Freezes, Saves (martillo y gancho), Lasts, Muertes, Eficiencia, Tiempo congelado, Precisión de Hook y Balance Neto (`+/-`).
* **Animación Dinámica Estilo F1 (`ac_mini_statboard_anim`):** Transiciones suaves al cambiar de puesto con destellos verdes o rojos.
* **Miniaturas de Skins (`ac_mini_statboard_show_tees`):** Avatar actualizado en vivo de cada jugador en la tabla.
* **Persistencia y Eficiencia:** Opción de conservar estadísticas tras `/kill` (`ac_statboard_keep_on_death`), autoguardado (`ac_statboard_auto_save`) y cálculo en segundo plano opcional (`ac_statboard_background_calc`).

---

### 5. Perfiles de Jugador KoG y DDNet
Consulta estadísticas completas dentro del juego sin abrir un navegador:
* **Doble Origen (`profile <nombre>`):** Alterna entre **DDNet** y **King of Gores (KoG.tw)** mediante `ac_profile_source`.
* **Búsqueda Case-Insensitive y Cache Inteligente:** Resuelve nombres automáticamente y protege las consultas con cooldown escalonado ante Cloudflare.
* **Visor de Dificultades KoG y Voto Rápido:** Clasificación por dificultad (Easy, Main, Hard, Insane, Extreme, Mod) y botón **Votar Dif** en un clic.
* **Modo Cooperativo de Equipo (`ac_profile_view_mode 1`):** Cruza mapas terminados por tu equipo para resaltar los mapas pendientes en común.

---

### 6. Gameskins, Entities, Single Assets y Editor de Assets
* **Presencia AClient en la Nube:** Identifica a los usuarios de AClient con su logo en el **Scoreboard (Tab)** y visualiza sus gameskins (`ac_show_remote_gameskins`) y packs de entities al hookear (`ac_show_remote_entities_on_hook`).
* **Descarga Automática y Limitador de Velocidad:** Descarga en caliente de gameskins (`cl_download_gameskins`) y entities (`cl_download_entities`) con **limitador de ancho de banda** (`ac_download_speed_limit_kbps`), opción de descargar skins solo cuando estás congelado (`ac_download_skins_frozen`) y acciones rápidas en Tab (`ac_scoreboard_gameskin_actions`).
* **Single Assets:** Personaliza por separado partículas, emoticons, HUD, extras y otros recursos individuales.
* **Editor Integrado de Assets:** Previsualiza, recorta y combina texturas de juego en vivo.

---

### 7. Práctica Rápida (Fast Practice / Modo Fantasma)
Entrena saltos, partes complejas o mecánicas de martillo sin salir de la partida ni perder tu progreso:
* **Activación Inmediata (`fast_practice_toggle`):** Crea un mundo de simulación local con control total de tu tee (y soporte de dummy).
* **Fidelidad de Input:** Respeta tu motor de Fast Input activo (`aX30`, `aXv2` con *lookahead*, `Best`, etc.) incluso si tu tee real está en freeze, con opción de override dedicado (`ac_fast_practice_fast_input_override`).
* **Fantasma de Referencia y Auto-Spec:** Muestra tu posición real (`ac_fast_practice_ghost_alpha`) y permite pasar el tee original a `/spec` (`ac_fast_practice_spec_original`) sin congelar visualmente a los demás jugadores.
* **Comandos Integrados:** `/tp`, `/tc`, `/invincible`, `/weapons`, `/save`, `/load`, `/fastinput`, `/r` y `/back`.

---

### 8. Visuales, Hitbox Real, Motion Blur y Fondos Multimedia
* **Hitbox Real (`bc_show_real_hitbox` / `bc_show_real_hitbox_color`):** Dibuja un punto en el centro exacto de tu hitbox real con color y transparencia configurables (renderizado con LUT en compilación, 0 llamadas a `cos`/`sin` por frame).
* **Motion Blur (`ac_motion_blur` / `ac_motion_blur_strength`):** Difuminado de movimiento mediante mezcla de frames en OpenGL y Vulkan.
* **Fondos Multimedia (`ac_menu_media_background` / `ac_game_media_background`):** Usa imágenes, GIFs animados o videos (`mp4`/`webm`) como fondo del menú principal o del juego.
* **Bloque Hookeado (Hook Glow):** Ilumina el bloque que estás enganchando con halo luminoso o modo Rainbow RGB (`ac_hooked_tile`).
* **Tema Dark-Glass y Gradientes:** Interfaz moderna personalizable (`ac_modern_ui`), gradientes de color en nameplates (`ac_nameplate_gradient_*`) y **Modo Focus** (`cl_focus_mode`) libre de distracciones.

---

### 9. HUD Modular, Keystrokes y Frametime
* **Editor de HUD Interactivo:** Arrastra, escala y posiciona libremente módulos de la interfaz (Keystrokes, Music Player, RaceStats, etc.) en vivo.
* **Keystrokes Teclado + Ratón (`ac_keystrokes_keyboard` / `ac_keystrokes_mouse`):** 3 estilos seleccionables (`ac_keystrokes_style`): **Clásico**, **Minecraft** y **DDNet**, con presets WASD minimal, full, micro y solo A/D.
* **Velocímetro y Frametime:** Lectura en tiempo real de velocidad (`ac_hud_speedometer`) y frametime en ms (`ac_show_frametime`), además de indicadores de compañeros congelados.

---

### 10. Suite de Moderación y Auto-Preservación de Demos
* **Acciones Contextuales en Scoreboard:** Clic derecho sobre cualquier jugador para Mute, Kick y Ban con presets configurables.
* **Auto-Grabación ante Sanciones (`cl_mod_record_on_punish`):** Extrae automáticamente los últimos 3 minutos en `demos/replays/` preservando el corte y la demo completa.
* **Arma de Moderación (`tc_mod_weapon`):** Ejecuta acciones apuntando y disparando al objetivo.
* **Reproductor Mejorado de Demos:** Marcadores de corte (`cl_demo_slice_begin`/`end`), velocímetro e indicadores de velocidad.

---

### 11. Automatizaciones, Chat QoL, Amigos y Notificaciones AFK
* **Pestaña de Amigos:** Gestión rápida de amigos conectados, estado y servidor actual.
* **Auto Team Lock (`ac_auto_team_lock`):** Envía `/lock 1` automáticamente tras unirte a un equipo.
* **Invitaciones de Equipo Mejoradas:** Soporte de `/invite friends`, `team_invite` (`/team last`) compatible con equipos `>= 64` y saludo rápido (`greet_last` / `ac_greet_message`).
* **Chat Silencioso y Scroll de Historial:** Oculta la burbuja de escritura (`ac_silent_typing` / `ac_hide_others_chat_bubbles`) y recorre hasta `512` líneas del historial (`ac_chat_max_lines`) con la rueda del ratón sin cambiar de arma.
* **Notificaciones de Escritorio y AFK:** Auto-respuesta AFK (`ac_afk_auto_reply`) y alertas de Windows / sonido / parpadeo al descongelarte (`ac_notify_unfreeze`) o cambiar de tile (`ac_change_tile_notification`).

---

### 12. Traducción Automática, Binds Avanzados y Mini-Juegos
* **Traducción en Tiempo Real (`translate_auto`):** Traduce mensajes entrantes al idioma configurado (`tc_translate_target`) con soporte embebido de idiomas.
* **Rueda de Binds (Bindwheel), Bindchat y Warlist:** Menú radial de comandos, triggers de chat y seguimiento de jugadores/clanes con colores personalizados.
* **Ajedrez Integrado:** Mini-juego de ajedrez con partidas locales y modo 1v1 en servidor.

---

### 13. FPS Booster y Optimizador Gráfico
* **Interruptor Maestro (`ac_optimizer` / `ac_optimizer_toggle`):** Perfil inmediato de alto rendimiento y baja latencia.
* **Supresión Real de Partículas (`ac_optimizer_disable_particles`):** Desactiva partículas de CPU/GPU conservando todos los sonidos.
* **Recorte de Quads y Alto Detalle (`ac_optimizer_disable_quads` / `ac_optimizer_disable_high_detail`):** Saltea capas pesadas sin sobrescribir tu `gfx_high_detail`.
* **FPS Fog (`ac_optimizer_fps_fog`):** Recorte por AABB en modo **Radio fijo en tiles** (`ac_optimizer_fps_fog_radius_tiles`) o **% dinámico de Zoom** (`ac_optimizer_fps_fog_zoom_percent`).
* **Prioridades de Windows:** Prioridad Alta para DDNet (`ac_optimizer_high_priority`) y opción de mantener Discord en prioridad Normal (`ac_optimizer_discord_normal_priority`).

---

### 14. Relación de Aspecto Personalizada y Black Bars
* **Presets Competitivos y Proporción Libre (`ac_custom_aspect_ratio`):** `4:3`, `16:10`, `5:4`, `16:9`, `21:9` o relación `Ancho:Alto` libre manteniendo resolución nativa.
* **Black Bars o Stretched (`ac_custom_aspect_ratio_black_bars`)** y modo **Solo en partida** (`ac_custom_aspect_ratio_ingame_only`) sin recrear el swapchain ni recargar texturas en OpenGL o Vulkan.

---

## Descarga, Instalación y Actualizador Integrado

### Windows x64 (Instalación Completa)
1. Ve a **[Últimas Releases](https://github.com/AgusClient/AClient/releases/latest)**.
2. Descarga **`AClient-windows-vX.Y.Z.zip`**:
   * Incluye `DDNet.exe` (64 bits), la carpeta [`data/`](data/) completa (con shaders `.spv` para Vulkan 1.1.0), todas las DLLs (`SDL2.dll`, `libcurl.dll`, `opus`, `ffmpeg`, etc.) y recursos iniciales.
   * Descomprime en una carpeta nueva y ejecuta `DDNet.exe`.

### Actualización Rápida
* **Desde el juego:** Abre **Ajustes → AClient** y usa el **Actualizador Integrado** para descargar y reemplazar `DDNet.exe` automáticamente en un clic.
* **Manual:** Descarga únicamente `DDNet.exe` de la última release y reemplaza el archivo en tu carpeta de AClient.

---

## Guía Rápida de Comandos y Variables (cvars)

### Fast Input, Predicción y Snap Tap
| Variable / Comando | Defecto | Descripción |
| :--- | :---: | :--- |
| `ac_inputs` | `8` | Motor de entrada: `0` Off, `1` Fast, `2` Best, `3` Saiko, `4` Delta, `5` F, `6` Cloud, `7` AClient, `8` aX30, `9` aXv2 |
| `ac_ax30_input_amount` / `ac_axv2_input_amount` | `100` | Desfase del motor aX30 / aXv2 (en centésimas de tick) |
| `ac_ax30_adaptive_jitter` / `ac_axv2_adaptive_jitter` | `0` / `1` | Compensación adaptativa de jitter por RTT real |
| `ac_ax30_collision_clamp` / `ac_axv2_collision_clamp` | `0` / `1` | Filtro de seguridad perimetral de colisión |
| `ac_input_split_hook_move` | `0` | Desacopla el offset del gancho respecto al movimiento A/D |
| `ac_fast_input_others_only_frozen` | `0` | Predice a otros jugadores solo si están congelados |
| `bc_snap_tap` | `0` | Activa Snap Tap (prioridad de última dirección A/D; bloqueado en DDNet) |
| `bc_snap_tap_delay` | `0` | Delay de cambio de dirección en Snap Tap (`0–200 ms`, `0` = instantáneo) |

### Voice Chat y Music Player
| Variable / Comando | Defecto | Descripción |
| :--- | :---: | :--- |
| `ac_voice_enabled` | `0` | Activa Team Voice Chat (UDP + Opus) |
| `ac_voice_mode` | `0` | Modo de micrófono (`0` Push-to-Talk, `1` VAD) |
| `ac_voice_volume` / `ac_voice_mic_gain` | `100` | Volumen entrante (`0–200%`) y ganancia de micrófono (`20–300%`) |
| `bc_music_player` | `0` | Muestra la isla superior del Music Player |
| `bc_music_player_show_lyrics` | `0` | Activa letras sincronizadas en el Music Player |
| `ac_music_share_volume` | `60` | Volumen de música compartida 1-a-1 (`0–200%`, ajustable en ESC) |
| `ac_music_prev` / `ac_music_playpause` / `ac_music_next` | - | Comandos bindeables de pista anterior, pausa/play y siguiente |

### Visuales, RaceStats y HUD
| Variable / Comando | Defecto | Descripción |
| :--- | :---: | :--- |
| `bc_show_real_hitbox` | `0` | Muestra un punto en el centro exacto de tu hitbox real |
| `bc_show_real_hitbox_color` | `$FFFFFFFF` | Color con alpha del punto de hitbox real |
| `ac_motion_blur` / `ac_motion_blur_strength` | `0` / `50` | Activa Motion Blur e intensidad de mezcla (`0–95%`) |
| `ac_mini_statboard` | `0` | Activa el overlay de RaceStats en el HUD |
| `ac_statboard_background_calc` | `0` | Calcula métricas en segundo plano con el overlay oculto |
| `ac_keystrokes_style` | `0` | Estilo de Keystrokes (`0` Clásico, `1` Minecraft, `2` DDNet) |
| `ac_keystrokes_keyboard` / `ac_keystrokes_mouse` | `0` | Muestra el HUD de teclado y/o ratón en pantalla |
| `ac_download_speed_limit_kbps` | `256` | Límite de descarga en KB/s para skins, gameskins y entities (`0` = sin límite) |
| `ac_download_skins_frozen` | `1` | Descarga skins del tee solo cuando estás congelado |
| `ac_show_frametime` / `ac_hud_speedometer` | `0` | Monitor de frametime en ms y velocímetro digital |
| `cl_focus_mode` | `0` | Modo Focus (oculta HUD/chat/overlays según configuración) |

### FPS Booster, Aspect Ratio y Chat
| Variable / Comando | Defecto | Descripción |
| :--- | :---: | :--- |
| `ac_optimizer` / `ac_optimizer_toggle` | `0` | Interruptor maestro del optimizador / booster de FPS |
| `ac_optimizer_fps_fog` | `0` | Recorta el renderizado al área enfocada de cámara |
| `ac_optimizer_high_priority` | `0` | Prioridad Alta para DDNet en Windows |
| `ac_optimizer_discord_normal_priority` | `0` | Mantiene Discord en prioridad Normal mientras el optimizador está activo |
| `ac_custom_aspect_ratio` / `ac_custom_aspect_ratio_mode` | `0` / `0` | Relación de aspecto personalizada (`4:3`, `16:10`, `5:4`, `16:9`, `21:9`, Custom) |
| `ac_chat_max_lines` | `64` | Historial de líneas del chat con scroll (`64–512`) |

---

## Compilación desde el Código Fuente

### Requisitos Previos
* **CMake** 3.16 o superior.
* Compilador C++ con soporte para **C++20** (MSVC 2022 en Windows o Clang/GCC en Linux).
* **Cargo / Rust** (para compilar los módulos del puente de Rust).
* **Python** 3.x.

### Pasos de Compilación (Windows x64 - CMake)

```powershell
# 1. Clonar el repositorio
git clone https://github.com/AgusClient/AClient.git
cd AClient

# 2. Generar el proyecto con CMake
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release

# 3. Compilar el cliente
cmake --build . --config Release --target game-client -j 8
```

El ejecutable resultante estará en `build/Release/DDNet.exe`.

---

## Créditos y Licencia

* **[DDraceNetwork (DDNet)](https://ddnet.org):** Base de código abierta mantenida por Dennis Felsing (`def-`) y la comunidad de DDNet.
* **[Teeworlds](https://teeworlds.com):** Juego original creado por Magnus Auvinen (`matricks`).
* **[TClient](https://github.com/TaterClient/TClient):** Base de herramientas extendidas.
* **[BestClient](https://github.com/BestProjectTeam/BestClient) ([bestclient.fun](https://bestclient.fun)):** Créditos al equipo de **BestProjectTeam** por el **Music Player HUD**, **Hitbox Real**, **Snap Tap**, **Keystrokes HUD**, **Editor de HUD / HUD Layout** modular y la base de **Práctica Rápida (Fast Practice)** adaptados, optimizados e integrados en AClient.
* **AClient:** Desarrollado, adaptado y optimizado por el equipo de **[AgusClient](https://github.com/AgusClient/AClient)**.

Distribuido bajo la licencia [Zlib](license.txt) junto con las licencias correspondientes de dependencias de terceros en [license.txt](license.txt).
