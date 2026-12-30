/* Keep ELF and program headers in the first 4 KiB LOAD segment for QuRT rtld. */
PHDRS {
  text PT_LOAD FILEHDR PHDRS FLAGS(5);
  data PT_LOAD FLAGS(6);
  dynamic PT_DYNAMIC FLAGS(6);
}

SECTIONS {
  . = 0 + SIZEOF_HEADERS;
  .dynsym : { *(.dynsym) } :text
  .hash : { *(.hash) } :text
  .dynstr : { *(.dynstr) } :text
  .rela.dyn : { *(.rela.dyn) } :text
  .rela.plt : { *(.rela.plt) } :text
  .note.gnu.build-id : { *(.note.gnu.build-id) } :text
  .rodata : { *(.rodata*) } :text
  .text : { *(.text*) *(.plt*) } :text

  . = ALIGN(0x1000);
  .dynamic : { *(.dynamic) } :data :dynamic
  .data : { *(.data*) } :data
  .got : { *(.got*) } :data
  .bss : { *(.bss*) *(COMMON) } :data
}
