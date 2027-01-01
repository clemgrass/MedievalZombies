# Los assets del juego. Cada .blend queda cocinado en la misma ruta dentro del build:
# assets/models/room.blend → <build>/assets/models/room.mzasset.
set(models
    models/room.blend
    models/training_post.blend
)
mz_cook_blend(assets ${models})

# El paquete con todos ellos, <build>/assets/game.mzpak. En Release va dentro del juego
# (game/CMakeLists.txt); en los demás presets solo lo usan los tests. Es parte del target assets:
# quien pide lo cocinado también lo recibe.
list(TRANSFORM models REPLACE "\\.blend$" ".mzasset")
mz_package(game_package game.mzpak ${models})
add_dependencies(assets game_package)
