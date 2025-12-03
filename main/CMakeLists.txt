idf_component_register(
    SRCS 
        "main.c"
        "../components/sx127x/examples/common/esp_utils/esp_utils.c"
        "src/lm75db.c"

    INCLUDE_DIRS 
        "include"      # Make header files visible to this component
        "."               # Optional: include current directory

    PRIV_REQUIRES 
        sx127x

    PRIV_INCLUDE_DIRS 
        "../components/sx127x/examples/common/esp_utils"
)
