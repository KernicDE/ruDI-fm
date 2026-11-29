use cxx_qt_build::CxxQtBuilder;

fn main() {
    CxxQtBuilder::new()
        .file("src/lib.rs")
        .qt_module("Core")
        .qt_module("Gui")
        .qt_module("Widgets")
        .build();
}
