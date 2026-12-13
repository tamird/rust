use std::io::{self, Cursor, Seek, Write};

use ar_archive_writer::{
    ArchiveKind, COFFShortExport, DEFAULT_OBJECT_READER, MachineTypes, NewArchiveMember,
    write_archive_to_stream,
};
use object::read::archive::ArchiveFile;
use object::{FileKind, Object};

pub(super) fn write_import_library(
    output: &mut (impl Write + Seek),
    dll: &str,
    exports: &[COFFShortExport],
    machine: MachineTypes,
) -> io::Result<()> {
    let mut coff = Cursor::new(Vec::new());
    ar_archive_writer::write_import_library(&mut coff, dll, exports, machine, true, true, &[])?;
    let contents = coff.into_inner();
    let archive = ArchiveFile::parse(contents.as_slice()).map_err(io::Error::other)?;
    let mut members = Vec::new();
    for (index, member) in archive.members().enumerate() {
        let member = member.map_err(io::Error::other)?;
        let data = member.data(contents.as_slice()).map_err(io::Error::other)?;
        // Until binutils 2.40, GNU ld recognized a short import library only when
        // all its DLL members shared a name. An rlib can contain imports from
        // several DLLs. Give ld the sort order it otherwise derives at link time:
        // the descriptor first, then the imports, then the null terminators.
        // https://sourceware.org/git/?p=binutils-gdb.git;a=commitdiff;h=46bbc1c07
        let order = if FileKind::parse(data).map_err(io::Error::other)? == FileKind::CoffImport {
            'b'
        } else {
            let file = object::File::parse(data).map_err(io::Error::other)?;
            if file.section_by_name(".idata$2").is_some() { 'a' } else { 'c' }
        };
        // Keep each DLL together even when one name is a prefix of another.
        let name = format!("{}-{dll}.{order}{index}.o", dll.len());
        members.push(NewArchiveMember::new(data, &DEFAULT_OBJECT_READER, name));
    }
    write_archive_to_stream(output, &members, ArchiveKind::Gnu, false, None)
}
