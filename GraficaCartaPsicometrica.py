import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
import math

#psicometriagraficarcarta

def MPvs(T):
    if -100 <= T < 0:
        return [-5.6745359e3, 6.3925247, -9.677843e-3,
                6.2215701e-7, 2.0747825e-9, -9.484024e-13, 4.1635019]
    elif 0 <= T < 200:
        return [-5.8002206e3, 1.3914993, -4.8640239e-2,
                4.1764768e-5, -1.4452093e-8, 0.0, 6.5459673]
    else:
        return []

def Pvs(Tk, coef):
    if not coef: return np.nan
    return np.exp(coef[0]/Tk + coef[1] + coef[2]*Tk + coef[3]*Tk**2 +
                  coef[4]*Tk**3 + coef[5]*Tk**4 + coef[6]*np.log(Tk))

def Pv(HR,Pvs_val):
    return (HR/100)*Pvs_val

def W(P,Pv_val):
    return 0.621945*(Pv_val/(P-Pv_val))

def Ws(P,Pvs_val):
    return 0.621945*(Pvs_val/(P-Pvs_val))

def h(T,W_val):
    return 1.006*T+W_val*(2501+1.805*T)

def W_know_h(h_const, Tbs):

    return (h_const - 1.006 * Tbs) / (2501 + 1.805 * Tbs)

#configuracion

Z_graf = 2250 # msnm
P_graf = (101325.0 * math.pow((1 - (2.25577e-5) * Z_graf), 5.2259))

print(f"Presión para la gráfica: {P_graf:.2f} Pa")

Tbs_ejeX = np.linspace(-10, 55, 200) #rango 
Tk_ejeX = Tbs_ejeX + 273.15

fig, ax = plt.subplots(figsize=(14, 8))
ax.set_ylim(0, 0.035)
ax.set_xlim(-5, 55)


print("Dibujando curvas de Humedad Relativa...")
for hr in np.arange(10, 101, 10):
    vector_w_hr = []
    for k in Tbs_ejeX:
        coef_temp = MPvs(k)
        Tk_temp = k + 273.15
        pvs_temp = Pvs(Tk_temp, coef_temp)
        pv_temp = (hr / 100) * pvs_temp
        w_temp = W(P_graf, pv_temp)
        vector_w_hr.append(w_temp)
    
    if hr == 100:
        ax.plot(Tbs_ejeX, vector_w_hr, color='black', lw=2, label='Saturación (100% HR)')
    else:
        ax.plot(Tbs_ejeX, vector_w_hr, color='blue', linestyle='--', lw=0.7, alpha=0.6)
        
        # HR
        idx_label = np.searchsorted(vector_w_hr, 0.020) # W
        if idx_label < len(Tbs_ejeX):
             ax.text(Tbs_ejeX[idx_label], vector_w_hr[idx_label], f'{hr}%', 
                     color='blue', fontsize=8, rotation=40, alpha=0.8)

print("Dibujando líneas de Bulbo Húmedo...")
for tbh_val in np.arange(-5, 40, 5):
    coef_sat = MPvs(tbh_val)
    pvs_sat = Pvs(tbh_val + 273.15, coef_sat)
    ws_sat = Ws(P_graf, pvs_sat)
    
    h_const = h(tbh_val, ws_sat)
    
    Tbs_line = Tbs_ejeX[Tbs_ejeX >= tbh_val]
    
    vector_w_tbh = W_know_h(h_const, Tbs_line)
            
    ax.plot(Tbs_line, vector_w_tbh, color='green', linestyle='-.', lw=0.6, alpha=0.5)
    

    if ws_sat > ax.get_ylim()[0] and ws_sat < ax.get_ylim()[1]:
        ax.text(tbh_val - 1.5, ws_sat + 0.0005, f'{tbh_val}°C', 
                color='green', ha='right', va='center', fontsize=8, weight='bold')


print("Leyendo archivo 'datalog.txt' y graficando puntos...")

try:
 
    df = pd.read_csv("datalog_1.txt", sep=',', skipinitialspace=True)
    
    # datos tbs y phi DHT11
    #tbs_data = df['Tbs2_C'].values
    #hr_data = df['phi2_%'].values

    # datos tbs y phi Termistores
    tbs_data = df['Tbs_C'].values
    hr_data = df['phi_%'].values
    
    w_puntos = []
    tbs_puntos = []
    
    for i in range(len(tbs_data)):
        tbs = tbs_data[i]
        hr = hr_data[i]
        
        coef = MPvs(tbs)
        Tk = tbs + 273.15
        pvs_punto = Pvs(Tk, coef)
        pv_punto = Pv(hr, pvs_punto)
        w_punto = W(P_graf, pv_punto)
        
        tbs_puntos.append(tbs)
        w_puntos.append(w_punto)

    # Graficar los puntos
    puntos_plot = ax.scatter(tbs_puntos, w_puntos, 
                             color='magenta', 
                             s=15,                # Tamaño del punto
                             edgecolor='black',   # Borde negro fino
                             linewidth=0.5,
                             alpha=0.7,           # Transparencia
                             zorder=10,           # Al frente
                             label='Datos Generados')

except FileNotFoundError:
    print("ERROR: No se encontró el archivo 'datalogN.txt'. Asegúrate de generarlo primero.")
except Exception as e:
    print(f"ERROR al procesar datos: {e}")

#configuracion grafico
ax.set_xlabel("Temperatura de Bulbo Seco (°C)", fontsize=12)
ax.set_ylabel("Relación de Humedad (kg agua / kg aire seco)", fontsize=12)
ax.set_title(f"Carta Psicrométrica (Z={Z_graf}m, P={P_graf:.0f} Pa)", fontsize=14, weight='bold')
ax.grid(True, linestyle=':', alpha=0.6)
ax.legend(loc='upper left')

plt.tight_layout()
print("Mostrando gráfica...")
plt.show()