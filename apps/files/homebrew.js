async function main() {
    return {
        mainText: "Files",
        secondaryText: "Look through folders and read logs",
        onclick: async () => ({
            path: "/data/homebrew/files/files.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
