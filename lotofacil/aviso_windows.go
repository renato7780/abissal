package main

import (
	"syscall"
	"unsafe"
)

// avisar mostra o erro em uma caixa do Windows, já que o programa não tem console.
func avisar(msg string) {
	texto, err := syscall.UTF16PtrFromString(msg)
	if err != nil {
		return
	}
	titulo, _ := syscall.UTF16PtrFromString("Palpites das Loterias")
	const iconeErro = 0x10
	syscall.NewLazyDLL("user32.dll").NewProc("MessageBoxW").Call(0, uintptr(unsafe.Pointer(texto)), uintptr(unsafe.Pointer(titulo)), iconeErro)
}
