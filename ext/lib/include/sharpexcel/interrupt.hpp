// Uzun süren işlemleri dışarıdan durdurma.
#pragma once

namespace sharpexcel {

/// Okuma, yazma ve hesaplama sırasında düzenli aralıklarla çağrılır; istisna fırlatırsa işlem
/// yarıda kesilir ve istisna, işlemi başlatan çağrıdan dışarı çıkar. Süre sınırı ya da iptal
/// düğmesi için kullanılır. Her iş parçacığının kendi işleyicisi vardır; nullptr kapatır.
using InterruptHandler = void (*)();
void setInterruptHandler(InterruptHandler handler) noexcept;

}  // namespace sharpexcel
