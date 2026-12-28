async function main() {
    return {
        mainText: "Controller Lab",
        secondaryText: "Speak into the controller, feel every effect",
        onclick: async () => ({
            path: "/data/beaklab/controller-lab.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
