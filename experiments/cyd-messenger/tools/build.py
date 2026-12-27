# PlatformIO runs this before each build.
import os

Import("env")  # noqa: F821

# Library code keeps the paths it was compiled from; without this they would show the builder's account name.
for folder, name in ((env.subst("$PROJECT_CORE_DIR"), "/toolchain"), (env.subst("$PROJECT_DIR"), "/cyd-messenger")):  # noqa: F821
    for spelling in {folder, folder.replace("\\", "/")}:
        env.Append(CCFLAGS=[f"-fmacro-prefix-map={spelling}={name}"])  # noqa: F821


# One file for a first install at address 0: start code, storage layout and firmware. The gaps erase old settings.
def whole_image(target, source, env):
    image = bytearray()
    parts = [(int(str(at), 0), env.subst(path)) for at, path in env["FLASH_EXTRA_IMAGES"]]
    parts.append((int(env.subst("$ESP32_APP_OFFSET"), 0), env.subst("$BUILD_DIR/${PROGNAME}.bin")))
    for at, path in sorted(parts):
        if at < len(image):
            raise ValueError("the parts of the image overlap")
        with open(path, "rb") as part:
            image += b"\xff" * (at - len(image)) + part.read()
    with open(os.path.join(env.subst("$BUILD_DIR"), "install.bin"), "wb") as out:
        out.write(image)


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", whole_image)  # noqa: F821
