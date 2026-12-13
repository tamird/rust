use std::path::PathBuf;

use crate::Optimization;

#[derive(Debug)]
pub struct Session {
    cpu: Option<String>,
    feature: Option<String>,
    symbols: Vec<String>,

    /// A file that `llvm-link` supports, like a bitcode file or an archive.
    files: Vec<PathBuf>,

    out_path: PathBuf,
}

impl Session {
    pub fn new(
        target: crate::Target,
        cpu: Option<String>,
        feature: Option<String>,
        out_path: PathBuf,
    ) -> Self {
        tracing::debug!(%target, ?cpu, ?feature, ?out_path, "new session created");

        Session { cpu, feature, symbols: Vec::new(), files: Vec::new(), out_path }
    }

    /// Add a file, like an rlib or bitcode file that should be linked
    pub fn add_file(&mut self, path: PathBuf) {
        self.files.push(path);
    }

    /// Add a Vec of symbols to the list of exported symbols
    pub fn add_exported_symbols(&mut self, symbols: Vec<String>) {
        self.symbols.extend(symbols);
    }

    /// Link and optimize the input modules, then emit target assembly.
    pub fn lto(&mut self, optimization: Optimization, debug: bool) -> anyhow::Result<()> {
        tracing::info!("linking {} bitcode inputs", self.files.len());
        rustc_llvm::bitcode_linker::link(
            &self.files,
            &self.symbols,
            &self.out_path,
            self.cpu.as_deref().unwrap_or_default(),
            self.feature.as_deref().unwrap_or_default(),
            &optimization.to_string(),
            debug,
        )
        .map_err(anyhow::Error::msg)
    }
}
