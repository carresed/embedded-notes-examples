# Default build (-fix): preload enabled, ARR and CCR changed together with UDIS (the article's fix).
# -bug: no preload, direct writes (the article's "Reproducing it"). -preload: preload enabled but
# ARR and CCR still written separately (the third trap). Add -DARTICLE_STRESS to run the article's
# glitch_test() instead of the pair test (for a scope).
add_example(pwm-preload-glitch         TARGET F401 SOURCES main.c DEFINES PWM_MODE=2)
add_example(pwm-preload-glitch-preload TARGET F401 SOURCES main.c DEFINES PWM_MODE=1)
add_example(pwm-preload-glitch-bug     TARGET F401 SOURCES main.c DEFINES PWM_MODE=0)
