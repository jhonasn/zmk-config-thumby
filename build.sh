  # -S zmk-usb-logging \
west build -p always -s zmk/app \
  -b nice_nano_v2 \
  -- \
  -DZMK_CONFIG="$PWD/config" \
  -DSHIELD=thumby \
  -DZMK_EXTRA_MODULES="$PWD" \
&& cp build/zephyr/zmk.uf2 ./thumby.uf2
