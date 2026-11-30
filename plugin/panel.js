const fields = {
    Sensitivity: [0, 100, 100], TrackingSpeed: [10, 100, 100], Resolution: [1, 16, 1],
    IdleSeconds: [0.1, 60, 5], MouseHoldMs: [100, 2000, 650]
};
const byId = id => document.getElementById(id);
const messages = ["Drawing disabled.", "Waiting for Photoshop.", "Mouse mode.", "Pen mode.",
    "Drawing paused. Press Ctrl+Alt+F8 to resume.", "Native pen input could not start."];
let addon;
let statusTimer;

function settings() {
    return Object.entries(fields).map(([key, [min, max, fallback]]) => {
        const field = byId(key);
        const value = Number(field.value);
        if (!field.value || !Number.isFinite(value) || value < min || value > max ||
            (key !== "IdleSeconds" && !Number.isInteger(value))) throw new Error("Enter " + min + " to " + max + " for " + key + ".");
        return value;
    });
}

function configure(values) {
    addon.configure(values[0], values[1], values[2], Math.round(values[3] * 1000), values[4]);
}

function apply() {
    try {
        const values = settings();
        configure(values);
        localStorage.setItem("nativeTrackingSettings", JSON.stringify(values));
        byId("status").textContent = "Tracking settings applied.";
    } catch (error) {
        byId("status").textContent = error.message;
    }
}

function refresh() {
    if (!addon) return;
    const next = addon.status();
    byId("status").textContent = messages[next] || "Native pen input unavailable.";
    byId("enable").disabled = next !== 0 && next !== 5;
    byId("pause").disabled = next === 0;
}

async function initialize() {
    try {
        const native = await require("touchpad.uxpaddon");
        let saved = [];
        try { saved = JSON.parse(localStorage.getItem("nativeTrackingSettings") || "[]") || []; } catch (error) {}
        Object.entries(fields).forEach(([key, [min, max, fallback]], index) => {
            byId(key).value = Number.isFinite(saved[index]) && saved[index] >= min && saved[index] <= max ? saved[index] : fallback;
        });
        addon = native;
        configure(settings());
        byId("enable").addEventListener("click", () => { addon.enable(); refresh(); });
        byId("pause").addEventListener("click", () => { addon.disable(); refresh(); });
        byId("apply").addEventListener("click", apply);
        byId("apply").disabled = false;
        refresh();
        statusTimer = setInterval(refresh, 900);
        window.addEventListener("unload", () => clearInterval(statusTimer));
    } catch (error) {
        byId("status").textContent = "Could not load the Windows pen add-on. " + error.message;
    }
}
initialize();
