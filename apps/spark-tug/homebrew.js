async function main() {
    return {
        mainText: "Spark Tug",
        secondaryText: "Pull sparks, push comets, dash and survive",
        onclick: async () => ({
            path: "/data/homebrew/spark-tug/spark-tug.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
