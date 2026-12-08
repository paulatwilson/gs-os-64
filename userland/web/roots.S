.section .rodata
.global web_roots
.global web_roots_end
web_roots:
.incbin "disk/web/roots.pem"
.byte 0
web_roots_end:
