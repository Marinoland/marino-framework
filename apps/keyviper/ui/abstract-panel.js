function abstractPanel(id) {
    this.id = id;

    this.show = function() {
        mainWindow.panel(this);
    }
}