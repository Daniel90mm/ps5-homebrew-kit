async function main() {
    return {
        mainText: "Lights at Sea",
        secondaryText: "Catch the lights before the sea does",
        onclick: async () => ({
            path: "/data/homebrew/starter/starter.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
