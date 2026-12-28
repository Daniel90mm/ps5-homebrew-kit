async function main() {
    return {
        mainText: "Island",
        secondaryText: "3D Island + Bonsai 9B",
        onclick: async () => ({
            path: "/data/beaklab/island-light-hearing.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
