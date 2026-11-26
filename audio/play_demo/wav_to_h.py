data = open("sound.raw", "rb").read()
with open("sound.h", "w") as f:
    f.write("const unsigned char sound_raw[] PROGMEM = {\n")
    f.write(",".join(str(b) for b in data))
    f.write("\n};\n")
    f.write("const unsigned int sound_raw_len = %d;\n" % len(data))