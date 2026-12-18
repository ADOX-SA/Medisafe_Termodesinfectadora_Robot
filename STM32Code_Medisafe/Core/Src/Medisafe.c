/*
 * Medisafe.c
 *
 * Maquina de estados supervisora de Medisafe.
 * La estructura toma como referencia la FSM de ENDOCLEAN2000.
 */

#include "Medisafe.h"
#include "relay_module.h"
#include "Medisafe_Gpio_Config.h"
#include "nextion.h"
#include "global_variables.h"
#include "user_gpio.h"
#include "ticket.h"
#include <stdio.h>
#include <string.h>

typedef enum
{
	MEDSAF_BUZZER_APAGADO = 0,
	MEDSAF_BUZZER_ERROR,
	MEDSAF_BUZZER_FIN,
	MEDSAF_BUZZER_TRANSICION
} MEDSAF_BUZZER_STATES_T;

static MEDSAF_FSM_STATES_T medsaf_state;
static MEDSAF_FSM_STATES_T medsaf_proximo_state;
static MEDSAF_PREPARE_TANK_STATES_T medsaf_prepare_tank_state;
static MEDSAF_PRE_WASH_STATES_T medsaf_pre_wash_state;
static MEDSAF_WASH_STATES_T medsaf_wash_state;
static MEDSAF_RINSE_STATES_T medsaf_rinse_state;
static MEDSAF_FINAL_RINSE_STATES_T medsaf_final_rinse_state;
static MEDSAF_DISINFECTION_STATES_T medsaf_disinfection_state;
static MEDSAF_COOLING_STATES_T medsaf_cooling_state;
static MEDSAF_FINISH_STATES_T medsaf_finish_state;

uint8_t medsaf_fsm_enable;
uint8_t medsaf_fsm_paused;
uint8_t medsaf_error_puerta;
uint8_t medsaf_error_nivel_maximo;
uint8_t medsaf_error_nivel_bacha;
uint8_t medsaf_error_llenado_timeout;
uint8_t medsaf_error_drenaje_timeout;
uint8_t medsaf_error_calefaccion_timeout;
uint8_t medsaf_error_calefactor;
uint8_t medsaf_error_termocuplas;
uint8_t medsaf_error_sobretemperatura;
uint8_t medsaf_error_temperatura;
uint8_t medsaf_error_detergente;
MEDSAF_MODO_T medsaf_modo = MEDSAF_MODO_ESTANDAR;
MEDSAF_PROGRAMA_T medsaf_programa = MEDSAF_PROGRAMA_P1;
MEDSAF_NIVEL_BACHA_T medsaf_nivel_bacha;
/* Filtro de confirmacion de los sensores de nivel (ver Medsaf_actualizar_nivel_bacha). */
static uint8_t medsaf_nivel_invalido_pendiente;
static uint32_t medsaf_nivel_invalido_desde;
static uint8_t medsaf_maximo_pendiente;
static uint32_t medsaf_maximo_desde;
static uint8_t medsaf_maximo_confirmado;
static const MEDSAF_MODE_CONFIG_T *medsaf_mode_config;

uint32_t medsaf_pre_wash_tic;
uint32_t medsaf_traba_puerta_tic;
uint32_t medsaf_puerta_cerrada_tic;
uint32_t medsaf_tapa_tic;
uint32_t medsaf_drenaje_extra_tic;
uint32_t medsaf_sendstate_tic;
uint32_t medsaf_llenado_timeout_tic;
uint32_t medsaf_drenaje_timeout_tic;
uint32_t medsaf_detergente_tic;
uint32_t medsaf_wash_tic;
uint32_t medsaf_degas_tic;
uint32_t medsaf_ultrasonido_total_tic;
uint32_t medsaf_ultrasonido_pulso_tic;
uint32_t medsaf_calefaccion_timeout_tic;
uint32_t medsaf_calefactor_control_tic;
uint32_t medsaf_calefactor_muestra_tic;
uint32_t medsaf_rinse_tic;
uint32_t medsaf_final_rinse_tic;
uint32_t medsaf_disinfection_tic;
uint32_t medsaf_cooling_tic;
uint32_t medsaf_cooling_timeout_tic;
uint32_t medsaf_buzzer_tic;
bool medsaf_buzzer_transiciones_enable = true;

static MEDSAF_BUZZER_STATES_T medsaf_buzzer_state;
static uint8_t medsaf_buzzer_pulsos;
static uint8_t medsaf_buzzer_on;
static uint16_t medsaf_buzzer_substate_anterior;

static uint8_t medsaf_salidas_pausa[16];
static uint32_t medsaf_pre_wash_tic_pausa;
static uint32_t medsaf_tapa_tic_pausa;
static uint32_t medsaf_drenaje_extra_tic_pausa;
static uint32_t medsaf_llenado_timeout_tic_pausa;
static uint32_t medsaf_drenaje_timeout_tic_pausa;
static uint32_t medsaf_detergente_tic_pausa;
static uint32_t medsaf_wash_tic_pausa;
static uint32_t medsaf_degas_tic_pausa;
static uint32_t medsaf_ultrasonido_total_tic_pausa;
static uint32_t medsaf_ultrasonido_pulso_tic_pausa;
static uint32_t medsaf_calefaccion_timeout_tic_pausa;
static uint32_t medsaf_calefactor_control_tic_pausa;
static uint32_t medsaf_calefactor_muestra_tic_pausa;
static uint32_t medsaf_rinse_tic_pausa;
static uint32_t medsaf_final_rinse_tic_pausa;
static uint32_t medsaf_disinfection_tic_pausa;
static uint32_t medsaf_cooling_tic_pausa;
static uint32_t medsaf_cooling_timeout_tic_pausa;
static uint8_t medsaf_ticket_activo;
static uint8_t medsaf_pausa_por_puerta;
static uint8_t medsaf_puerta_cierre_confirmando;
static uint8_t medsaf_ciclo_en_curso;
static uint8_t medsaf_reanudacion_manual_pendiente;
static char medsaf_ticket_proceso[16];
static char medsaf_ticket_falla[30];
static uint32_t medsaf_ticket_instancia_inicio_tic;
static uint32_t medsaf_ticket_duracion_instancia[MEDSAF_END + 1];
static uint8_t medsaf_ticket_instancia_ejecutada[MEDSAF_END + 1];
static MEDSAF_FSM_STATES_T medsaf_ticket_instancia_actual;

static MEDSAF_CALEFACTOR_CONTROL_T medsaf_calefactor_control;

typedef struct
{
	float temperatura_inicial_acumulada;
	float temperatura_final_acumulada;
	uint8_t muestras_iniciales;
	uint8_t muestras_finales;
	float termocupla_1_acumulada;
	float termocupla_2_acumulada;
	uint8_t muestras_termocuplas;
	uint8_t activo;
} MEDSAF_CALEFACTOR_MONITOR_T;

static MEDSAF_CALEFACTOR_MONITOR_T medsaf_calefactor_monitor;

static void Medsaf_cambiar_estado(MEDSAF_FSM_STATES_T medsaf_nuevo_estado);
static void Medsaf_detener_por_error(const char *medsaf_mensaje);
static uint8_t Medsaf_control_timeout_drenaje(void);
static void Medsaf_fsm_pre_wash_init(void);
static void Medsaf_fsm_wash_init(void);
static void Medsaf_fsm_rinse_init(void);
static void Medsaf_fsm_final_rinse_init(void);
static void Medsaf_fsm_disinfection_init(void);
static void Medsaf_fsm_cooling_init(void);
static void Medsaf_buzzer_fin_init(void);
static void Medsaf_buzzer_transicion_init(void);
static void Medsaf_buzzer_controlar_transicion(void);
static void Medsaf_ticket_iniciar(void);
static void Medsaf_ticket_finalizar(const char *medsaf_resultado);
static void Medsaf_ticket_cerrar_instancia_actual(void);
static void Medsaf_ticket_encolar_duraciones(void);

static uint8_t Medsaf_ciclo_activo(void)
{
	return medsaf_ciclo_en_curso;
}

static uint8_t Medsaf_puerta_temperatura_segura(void)
{
	/* Para seguridad se toma el sensor mas caliente, no el promedio. */
	return ((L1_realTemp <= MEDSAF_TEMP_COOLING) &&
			(L2_realTemp <= MEDSAF_TEMP_COOLING));
}

static void Medsaf_puerta_desbloquear_si_segura(void)
{
	if (!Medsaf_ciclo_activo() || Medsaf_puerta_temperatura_segura())
	{
		MEDSAF_PUERTA_ON
	}
	else
	{
		MEDSAF_PUERTA_OFF
	}
}

static void Medsaf_calefactor_monitor_stop(void)
{
	medsaf_calefactor_monitor.activo = 0;
	medsaf_calefactor_control_tic = 0;
	medsaf_calefactor_muestra_tic = 0;
}

static void Medsaf_calefactor_monitor_init(void)
{
	float medsaf_temperatura_actual;

	medsaf_temperatura_actual = (L1_realTemp + L2_realTemp) / 2.0f;
	if (medsaf_temperatura_actual >= MEDSAF_TEMP_CAMBIO_CONTROL_CALEFACTOR)
	{
		medsaf_calefactor_control.timeout = MEDSAF_TIMEOUT_CALEFACTOR_ALTA_TEMP;
		medsaf_calefactor_control.step_temperatura = MEDSAF_STEP_CALEFACTOR_ALTA_TEMP;
	}
	else
	{
		medsaf_calefactor_control.timeout = MEDSAF_TIMEOUT_CALEFACTOR_BAJA_TEMP;
		medsaf_calefactor_control.step_temperatura = MEDSAF_STEP_CALEFACTOR_BAJA_TEMP;
	}

	medsaf_calefactor_monitor.temperatura_inicial_acumulada = 0.0f;
	medsaf_calefactor_monitor.temperatura_final_acumulada = 0.0f;
	medsaf_calefactor_monitor.muestras_iniciales = 0;
	medsaf_calefactor_monitor.muestras_finales = 0;
	medsaf_calefactor_monitor.termocupla_1_acumulada = 0.0f;
	medsaf_calefactor_monitor.termocupla_2_acumulada = 0.0f;
	medsaf_calefactor_monitor.muestras_termocuplas = 0;
	medsaf_calefactor_monitor.activo = 1;
	medsaf_calefactor_control_tic = medsaf_calefactor_control.timeout;
	medsaf_calefactor_muestra_tic = 0;
}

static uint8_t Medsaf_calefactor_monitor_runcycle(void)
{
	float medsaf_temperatura_promedio;
	float medsaf_temperatura_inicial;
	float medsaf_temperatura_final;
	float medsaf_temperatura_1_promedio;
	float medsaf_temperatura_2_promedio;
	float medsaf_diferencia_temperaturas;
	uint32_t medsaf_diferencia_decimas;
	uint32_t medsaf_ventana_final;
	char medsaf_mensaje[60];

	if (!medsaf_calefactor_monitor.activo)
		return 1;

	medsaf_ventana_final = MEDSAF_TIME_MUESTRA_CALEFACTOR *
			MEDSAF_MUESTRAS_PROMEDIO_CALEFACTOR;

	if (!medsaf_calefactor_muestra_tic)
	{
		medsaf_temperatura_promedio = (L1_realTemp + L2_realTemp) / 2.0f;
		medsaf_calefactor_monitor.termocupla_1_acumulada += L1_realTemp;
		medsaf_calefactor_monitor.termocupla_2_acumulada += L2_realTemp;
		medsaf_calefactor_monitor.muestras_termocuplas++;

		if (medsaf_calefactor_monitor.muestras_termocuplas >=
			MEDSAF_MUESTRAS_PROMEDIO_CALEFACTOR)
		{
			medsaf_temperatura_1_promedio =
					medsaf_calefactor_monitor.termocupla_1_acumulada /
					medsaf_calefactor_monitor.muestras_termocuplas;
			medsaf_temperatura_2_promedio =
					medsaf_calefactor_monitor.termocupla_2_acumulada /
					medsaf_calefactor_monitor.muestras_termocuplas;
			medsaf_diferencia_temperaturas = medsaf_temperatura_1_promedio -
					medsaf_temperatura_2_promedio;
			if (medsaf_diferencia_temperaturas < 0.0f)
				medsaf_diferencia_temperaturas = -medsaf_diferencia_temperaturas;

			if (medsaf_diferencia_temperaturas >=
				MEDSAF_DIFERENCIA_MAX_TERMOCUPLAS)
			{
				medsaf_diferencia_decimas =
						(uint32_t)(medsaf_diferencia_temperaturas * 10.0f);
				snprintf(medsaf_mensaje, sizeof(medsaf_mensaje),
						 "Falla termocuplas Dif=%lu.%lu C",
						 (unsigned long)(medsaf_diferencia_decimas / 10),
						 (unsigned long)(medsaf_diferencia_decimas % 10));
				medsaf_error_termocuplas = 1;
				Medsaf_detener_por_error(medsaf_mensaje);
				Medsaf_calefactor_monitor_stop();
				return 0;
			}

			medsaf_calefactor_monitor.termocupla_1_acumulada = 0.0f;
			medsaf_calefactor_monitor.termocupla_2_acumulada = 0.0f;
			medsaf_calefactor_monitor.muestras_termocuplas = 0;
		}

		if (medsaf_calefactor_monitor.muestras_iniciales <
			MEDSAF_MUESTRAS_PROMEDIO_CALEFACTOR)
		{
			medsaf_calefactor_monitor.temperatura_inicial_acumulada +=
					medsaf_temperatura_promedio;
			medsaf_calefactor_monitor.muestras_iniciales++;
		}

		if ((medsaf_calefactor_control_tic <= medsaf_ventana_final) &&
			(medsaf_calefactor_monitor.muestras_finales <
			 MEDSAF_MUESTRAS_PROMEDIO_CALEFACTOR))
		{
			medsaf_calefactor_monitor.temperatura_final_acumulada +=
					medsaf_temperatura_promedio;
			medsaf_calefactor_monitor.muestras_finales++;
		}

		medsaf_calefactor_muestra_tic = MEDSAF_TIME_MUESTRA_CALEFACTOR;
	}

	if (medsaf_calefactor_control_tic)
		return 1;

	if (!medsaf_calefactor_monitor.muestras_iniciales ||
		!medsaf_calefactor_monitor.muestras_finales)
	{
		medsaf_error_calefactor = 1;
		Medsaf_detener_por_error("Falla medicion calefactor");
		Medsaf_calefactor_monitor_stop();
		return 0;
	}

	medsaf_temperatura_inicial =
			medsaf_calefactor_monitor.temperatura_inicial_acumulada /
			medsaf_calefactor_monitor.muestras_iniciales;
	medsaf_temperatura_final =
			medsaf_calefactor_monitor.temperatura_final_acumulada /
			medsaf_calefactor_monitor.muestras_finales;

	if ((medsaf_temperatura_final - medsaf_temperatura_inicial) <
		medsaf_calefactor_control.step_temperatura)
	{
		medsaf_error_calefactor = 1;
		Medsaf_detener_por_error("Falla calefactor");
		Medsaf_calefactor_monitor_stop();
		return 0;
	}

	/* Si aun no alcanzo el objetivo, comienza una nueva ventana de control. */
	Medsaf_calefactor_monitor_init();
	return 1;
}

static void Medsaf_ticket_iniciar(void)
{
	uint8_t medsaf_i;

	if (medsaf_ticket_activo)
		return;

	for (medsaf_i = 0; medsaf_i <= MEDSAF_END; medsaf_i++)
	{
		medsaf_ticket_duracion_instancia[medsaf_i] = 0;
		medsaf_ticket_instancia_ejecutada[medsaf_i] = 0;
	}
	medsaf_ticket_falla[0] = '\0';
	medsaf_ticket_instancia_actual = medsaf_state;
	medsaf_ticket_instancia_inicio_tic = HAL_GetTick();

	snprintf(medsaf_ticket_proceso, sizeof(medsaf_ticket_proceso),
			 "P%d %s", (int)medsaf_programa,
			 (medsaf_modo == MEDSAF_MODO_ROBOT) ? "ROBOT" : "ESTANDAR");
	Ticket_EnqHeader(REPRO1, "", "", "", "", medsaf_ticket_proceso);
	Ticket_EnqStepStartCached(REPRO1, medsaf_ticket_proceso);
	medsaf_ticket_activo = 1;
}

static void Medsaf_ticket_error(const char *medsaf_mensaje)
{
	char medsaf_evento[50];

	if (!medsaf_ticket_activo)
		return;

	snprintf(medsaf_evento, sizeof(medsaf_evento),
			 "ERROR: %s", medsaf_mensaje);
	strncpy(medsaf_ticket_falla, medsaf_mensaje, sizeof(medsaf_ticket_falla) - 1);
	medsaf_ticket_falla[sizeof(medsaf_ticket_falla) - 1] = '\0';
	Ticket_EnqEventRtc(REPRO1, medsaf_evento);
}

static void Medsaf_ticket_cerrar_instancia_actual(void)
{
	uint32_t medsaf_duracion;

	if (!medsaf_ticket_activo || (medsaf_ticket_instancia_actual > MEDSAF_END))
		return;

	medsaf_duracion = HAL_GetTick() - medsaf_ticket_instancia_inicio_tic;
	medsaf_ticket_duracion_instancia[medsaf_ticket_instancia_actual] += medsaf_duracion;
	medsaf_ticket_instancia_ejecutada[medsaf_ticket_instancia_actual] = 1;
	medsaf_ticket_instancia_actual = MEDSAF_END;
}

static void Medsaf_ticket_encolar_instancia(MEDSAF_FSM_STATES_T medsaf_instancia,
		const char *medsaf_nombre)
{
	if (!medsaf_ticket_instancia_ejecutada[medsaf_instancia])
		return;

	Ticket_EnqStageDuration(REPRO1, medsaf_nombre,
			medsaf_ticket_duracion_instancia[medsaf_instancia]);
}

static void Medsaf_ticket_encolar_duraciones(void)
{
	if (medsaf_mode_config->pre_wash_tic)
		Medsaf_ticket_encolar_instancia(MEDSAF_PRE_WASH, "Prelavado");
	if (medsaf_mode_config->wash_tic)
		Medsaf_ticket_encolar_instancia(MEDSAF_WASH, "Lavado con detergente");
	if (medsaf_mode_config->rinse_tic)
		Medsaf_ticket_encolar_instancia(MEDSAF_RINSE, "Enjuague");
	Medsaf_ticket_encolar_instancia(MEDSAF_FINAL_RINSE, "Enjuague final");
	if (medsaf_mode_config->disinfection_tic)
		Medsaf_ticket_encolar_instancia(MEDSAF_DISINFECTION, "Desinfeccion");
	Medsaf_ticket_encolar_instancia(MEDSAF_COOLING, "Enfriamiento");
}

static void Medsaf_ticket_finalizar(const char *medsaf_resultado)
{
	if (!medsaf_ticket_activo)
		return;

	Medsaf_ticket_cerrar_instancia_actual();
	Ticket_EnqStepEndRtc(REPRO1, medsaf_ticket_proceso);
	Medsaf_ticket_encolar_duraciones();
	Ticket_EnqFinish(REPRO1, medsaf_resultado, medsaf_ticket_falla);
	Ticket_EnqPrint(REPRO1);
	medsaf_ticket_activo = 0;
}

static void Medsaf_fsm_finish_runcycle(void)
{
	switch (medsaf_finish_state)
	{
	case MEDSAF_FINISH_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_finish_state = MEDSAF_FINISH_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_FINISH_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_finish_state = MEDSAF_FINISH_FIN;
		}
		break;

	case MEDSAF_FINISH_FIN:
		MEDSAF_fsm_off_sistema();
		medsaf_ciclo_en_curso = 0;
		Medsaf_puerta_desbloquear_si_segura();
		Medsaf_ticket_finalizar("STOP");
		Medsaf_cambiar_estado(MEDSAF_END);
		Nextion_ChangeState(REPRO1, Finalizado_NextionState);
		Nextion_SetButton_vis(REPRO1, Boton2_NextionButtons, Ocultar_NextionButtons);
		Nextion_SetButton_vis(REPRO1, Boton1_NextionButtons, Mostrar_NextionButtons);
		enqueue_nextion_command("data.L1_state.txt=\"END\"");
		enqueue_nextion_command("data.L1_substate.txt=\"FINALIZADO_MANUAL\"");
		Medsaf_buzzer_fin_init();
		medsaf_fsm_enable = 0;
		break;

	default:
		Medsaf_detener_por_error("Estado FINALIZAR invalido");
		break;
	}
}

static void Medsaf_fsm_prepare_tank_init(void)
{
	medsaf_prepare_tank_state = MEDSAF_PREPARE_TANK_INICIO;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_drenaje_extra_tic = 0;
}

static void Medsaf_fsm_prepare_tank_runcycle(void)
{
	switch (medsaf_prepare_tank_state)
	{
	case MEDSAF_PREPARE_TANK_INICIO:
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_prepare_tank_state = MEDSAF_PREPARE_TANK_FIN;
		}
		else
		{
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_prepare_tank_state = MEDSAF_PREPARE_TANK_DRENAR;
		}
		break;

	case MEDSAF_PREPARE_TANK_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_prepare_tank_state = MEDSAF_PREPARE_TANK_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_PREPARE_TANK_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_prepare_tank_state = MEDSAF_PREPARE_TANK_FIN;
		}
		break;

	case MEDSAF_PREPARE_TANK_FIN:
		Medsaf_fsm_pre_wash_init();
		Medsaf_cambiar_estado(MEDSAF_PRE_WASH);
		break;

	default:
		Medsaf_detener_por_error("Estado PREPARE_TANK invalido");
		break;
	}
}

static void Medsaf_buzzer_off(void)
{
	fsm_off_buzzer();
	medsaf_buzzer_state = MEDSAF_BUZZER_APAGADO;
	medsaf_buzzer_pulsos = 0;
	medsaf_buzzer_on = 0;
	medsaf_buzzer_tic = 0;
}

static void Medsaf_buzzer_error_init(void)
{
	fsm_off_buzzer();
	medsaf_buzzer_state = MEDSAF_BUZZER_ERROR;
	medsaf_buzzer_pulsos = 0;
	medsaf_buzzer_on = 0;
	medsaf_buzzer_tic = MEDSAF_TIME_BUZZER_ERROR;
}

static void Medsaf_buzzer_fin_init(void)
{
	medsaf_buzzer_state = MEDSAF_BUZZER_FIN;
	medsaf_buzzer_pulsos = 0;
	medsaf_buzzer_on = 1;
	fsm_on_buzzer();
	medsaf_buzzer_tic = MEDSAF_TIME_BUZZER_FIN;
}

static void Medsaf_buzzer_transicion_init(void)
{
	if (!medsaf_buzzer_transiciones_enable ||
		(medsaf_buzzer_state == MEDSAF_BUZZER_ERROR) ||
		(medsaf_buzzer_state == MEDSAF_BUZZER_FIN))
		return;

	medsaf_buzzer_state = MEDSAF_BUZZER_TRANSICION;
	medsaf_buzzer_pulsos = 0;
	medsaf_buzzer_on = 1;
	fsm_on_buzzer();
	medsaf_buzzer_tic = MEDSAF_TIME_BUZZER_TRANSICION;
}

static uint16_t Medsaf_get_substate_key(void)
{
	uint8_t medsaf_substate = 0;

	switch (medsaf_state)
	{
	case MEDSAF_PRE_WASH:
		medsaf_substate = (uint8_t)medsaf_pre_wash_state;
		break;
	case MEDSAF_WASH:
		medsaf_substate = (uint8_t)medsaf_wash_state;
		break;
	case MEDSAF_RINSE:
		medsaf_substate = (uint8_t)medsaf_rinse_state;
		break;
	case MEDSAF_FINAL_RINSE:
		medsaf_substate = (uint8_t)medsaf_final_rinse_state;
		break;
	case MEDSAF_DISINFECTION:
		medsaf_substate = (uint8_t)medsaf_disinfection_state;
		break;
	case MEDSAF_COOLING:
		medsaf_substate = (uint8_t)medsaf_cooling_state;
		break;
	default:
		break;
	}

	return ((uint16_t)medsaf_state << 8) | medsaf_substate;
}

static void Medsaf_buzzer_controlar_transicion(void)
{
	uint16_t medsaf_substate_actual = Medsaf_get_substate_key();

	if (medsaf_substate_actual == medsaf_buzzer_substate_anterior)
		return;

	medsaf_buzzer_substate_anterior = medsaf_substate_actual;
	if ((medsaf_state >= MEDSAF_PRE_WASH) &&
		(medsaf_state <= MEDSAF_COOLING))
		Medsaf_buzzer_transicion_init();
}

static void Medsaf_buzzer_runcycle(void)
{
	uint32_t medsaf_tiempo_buzzer;

	if (medsaf_buzzer_state == MEDSAF_BUZZER_APAGADO)
		return;

	if (medsaf_buzzer_state == MEDSAF_BUZZER_TRANSICION)
	{
		if (!medsaf_buzzer_tic)
			Medsaf_buzzer_off();
		return;
	}

	if (medsaf_buzzer_pulsos >= 3)
	{
		Medsaf_buzzer_off();
		return;
	}

	if (medsaf_buzzer_tic)
		return;

	medsaf_tiempo_buzzer = (medsaf_buzzer_state == MEDSAF_BUZZER_ERROR) ?
			MEDSAF_TIME_BUZZER_ERROR : MEDSAF_TIME_BUZZER_FIN;

	if (medsaf_buzzer_on)
	{
		fsm_off_buzzer();
		medsaf_buzzer_on = 0;
		medsaf_buzzer_pulsos++;
		if (medsaf_buzzer_pulsos < 3)
			medsaf_buzzer_tic = medsaf_tiempo_buzzer;
	}
	else
	{
		fsm_on_buzzer();
		medsaf_buzzer_on = 1;
		medsaf_buzzer_tic = medsaf_tiempo_buzzer;
	}
}

static void Medsaf_cambiar_estado(MEDSAF_FSM_STATES_T medsaf_nuevo_estado)
{
	Medsaf_ticket_cerrar_instancia_actual();
	medsaf_proximo_state = medsaf_nuevo_estado;
	medsaf_state = medsaf_proximo_state;
	if (medsaf_ticket_activo)
	{
		medsaf_ticket_instancia_actual = medsaf_nuevo_estado;
		medsaf_ticket_instancia_inicio_tic = HAL_GetTick();
	}
}

static uint8_t Medsaf_control_puerta(void)
{
	if (!MEDSAF_SENSOR_PUERTA)
	{
		medsaf_puerta_cerrada_tic = 0;
		medsaf_puerta_cierre_confirmando = 0;
		if (!medsaf_error_puerta)
		{
			/* Evita que la Nextion procese primero el mensaje de pausa manual. */
			medsaf_pausa_por_puerta = 1;
			Medsaf_fsm_pause();
			medsaf_error_puerta = 1;
			Medsaf_buzzer_error_init();
			/* Cambiar primero a Error para que el timer de Pausado no pise el texto. */
			Nextion_ChangeState(REPRO1, Error_NextionState);
			Nextion_Error(REPRO1, "Tapa abierta");
		}
		return 0;
	}

	if (medsaf_error_puerta && medsaf_pausa_por_puerta)
	{
		if (!medsaf_puerta_cierre_confirmando)
		{
			medsaf_puerta_cierre_confirmando = 1;
			medsaf_puerta_cerrada_tic = MEDSAF_TIME_PUERTA_CERRADA_ESTABLE;
			return 0;
		}

		if (medsaf_puerta_cerrada_tic)
			return 0;

		medsaf_puerta_cerrada_tic = 0;
		medsaf_puerta_cierre_confirmando = 0;
		medsaf_error_puerta = 0;
		Medsaf_buzzer_off();
		enqueue_nextion_command("data.L1_mensaje.txt=\"\"");
		Medsaf_fsm_continue();
		medsaf_pausa_por_puerta = 0;
		return 1;
	}

	return 1;
}

static uint8_t Medsaf_control_nivel_maximo(void)
{
	if (medsaf_maximo_confirmado)
	{
		if (!medsaf_error_nivel_maximo)
		{
			medsaf_error_nivel_maximo = 1;
			Medsaf_detener_por_error("Sensor nivel MAXIMO");
		}
		return 0;
	}

	return 1;
}

static void Medsaf_detener_por_error(const char *medsaf_mensaje)
{
	MEDSAF_fsm_off_sistema();
	medsaf_fsm_enable = 0;
	Medsaf_buzzer_error_init();
	Medsaf_ticket_error(medsaf_mensaje);
	Nextion_Error(REPRO1, medsaf_mensaje);
	Nextion_ChangeState(REPRO1, Error_NextionState);
	Nextion_SetButton_vis(REPRO1, Boton2_NextionButtons, Mostrar_NextionButtons);
}

static uint8_t Medsaf_control_nivel_invalido(void)
{
	if (medsaf_nivel_bacha == MEDSAF_BACHA_NIVEL_ERROR)
	{
		if (!medsaf_error_nivel_bacha)
			Medsaf_detener_por_error("Error sensores nivel bacha");

		medsaf_error_nivel_bacha = 1;
		return 0;
	}

	return 1;
}

static uint8_t Medsaf_control_detergente_inicio(void)
{
	if (!Medsaf_ciclo_activo() || (medsaf_state != MEDSAF_INIT) ||
		medsaf_ticket_activo)
		return 1;

	if (MEDSAF_NIVEL_DETERGENTE)
	{
		if (medsaf_error_detergente)
		{
			medsaf_error_detergente = 0;
			Medsaf_buzzer_off();
			enqueue_nextion_command("data.L1_mensaje.txt=\"\"");
			Nextion_ChangeState(REPRO1, Lavando_NextionState);
		}
		return 1;
	}

	if (!medsaf_error_detergente)
	{
		MEDSAF_fsm_off_sistema();
		medsaf_error_detergente = 1;
		Medsaf_buzzer_error_init();
		Nextion_Error(REPRO1, "Falta Detergente");
		Nextion_ChangeState(REPRO1, Error_NextionState);
	}

	return 0;
}

static uint8_t Medsaf_control_timeout_llenado(void)
{
	if (medsaf_llenado_timeout_tic)
		return 1;

	if (!medsaf_error_llenado_timeout)
		Medsaf_detener_por_error("Timeout llenado bacha");

	medsaf_error_llenado_timeout = 1;
	return 0;
}

static uint8_t Medsaf_control_timeout_drenaje(void)
{
	if (medsaf_drenaje_timeout_tic)
		return 1;

	if (!medsaf_error_drenaje_timeout)
		Medsaf_detener_por_error("Timeout drenaje bacha");

	medsaf_error_drenaje_timeout = 1;
	return 0;
}

static uint8_t Medsaf_control_calefaccion(float medsaf_temperatura_objetivo)
{
	if ((L1_realTemp > (medsaf_temperatura_objetivo + MEDSAF_MARGEN_SOBRETEMPERATURA)) ||
		(L2_realTemp > (medsaf_temperatura_objetivo + MEDSAF_MARGEN_SOBRETEMPERATURA)))
	{
		if (!medsaf_error_sobretemperatura)
			Medsaf_detener_por_error("Sobretemperatura bacha");

		medsaf_error_sobretemperatura = 1;
		return 0;
	}

	if (!medsaf_calefaccion_timeout_tic)
	{
		if (!medsaf_error_calefaccion_timeout)
			Medsaf_detener_por_error("Timeout calefaccion");

		medsaf_error_calefaccion_timeout = 1;
		return 0;
	}

	if (!Medsaf_calefactor_monitor_runcycle())
		return 0;

	return 1;
}

static void Medsaf_alternar_tapa_runcycle(void)
{
	if (medsaf_tapa_tic)
		return;

	if (MEDSAF_SOLIN_TAPA)
	{
		MEDSAF_SOLIN_TAPA_OFF
		medsaf_tapa_tic = MEDSAF_TIME_LUMEN_FLUSH;
	}
	else
	{
		MEDSAF_SOLIN_TAPA_ON
		medsaf_tapa_tic = MEDSAF_TIME_TAPA_SPRAY;
	}
}

static void Medsaf_fsm_pre_wash_init(void)
{
	medsaf_pre_wash_state = MEDSAF_PRE_WASH_INICIO;
	medsaf_pre_wash_tic = 0;
	medsaf_tapa_tic = 0;
	medsaf_drenaje_extra_tic = 0;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	Medsaf_calefactor_monitor_stop();
}

static void Medsaf_fsm_pre_wash_runcycle(void)
{
	switch (medsaf_pre_wash_state)
	{
	case MEDSAF_PRE_WASH_INICIO:
		if (!medsaf_mode_config->pre_wash_tic)
		{
			Medsaf_fsm_wash_init();
			Medsaf_cambiar_estado(MEDSAF_WASH);
			break;
		}
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		MEDSAF_fsm_on_cold_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_pre_wash_state = MEDSAF_PRE_WASH_LLENAR_FRIA;
		break;

	case MEDSAF_PRE_WASH_LLENAR_FRIA:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			MEDSAF_fsm_off_llenar_bacha();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			medsaf_tapa_tic = 0;
			medsaf_llenado_timeout_tic = 0;

			if (((L1_realTemp + L2_realTemp) / 2.0f) < MEDSAF_TEMP_PRE_WASH)
			{
				MEDSAF_fsm_on_calefactor();
				Medsaf_calefactor_monitor_init();
				medsaf_calefaccion_timeout_tic = MEDSAF_TIMEOUT_CALEFACCION;
				medsaf_pre_wash_state = MEDSAF_PRE_WASH_CALENTANDO;
			}
			else
			{
				MEDSAF_SOLIN_TAPA_ON
				medsaf_tapa_tic = MEDSAF_TIME_TAPA_SPRAY;
				medsaf_pre_wash_tic = medsaf_mode_config->pre_wash_tic;
				medsaf_pre_wash_state = MEDSAF_PRE_WASH_LAVANDO;
			}
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_PRE_WASH_COMPLETAR_LLENADO:
		/* Conservado por compatibilidad; el llenado actual termina en MEDIUM. */
		medsaf_pre_wash_state = MEDSAF_PRE_WASH_CALENTANDO;
		break;

	case MEDSAF_PRE_WASH_CALENTANDO:
		if (((L1_realTemp + L2_realTemp) / 2.0f) >= MEDSAF_TEMP_PRE_WASH)
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			MEDSAF_SOLIN_TAPA_ON
			medsaf_tapa_tic = MEDSAF_TIME_TAPA_SPRAY;
			medsaf_pre_wash_tic = medsaf_mode_config->pre_wash_tic;
			medsaf_calefaccion_timeout_tic = 0;
			medsaf_pre_wash_state = MEDSAF_PRE_WASH_LAVANDO;
		}
		else
		{
			if (!Medsaf_control_calefaccion(MEDSAF_TEMP_PRE_WASH))
				break;
		}
		break;

	case MEDSAF_PRE_WASH_LAVANDO:
		if (!medsaf_pre_wash_tic)
		{
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_pre_wash_state = MEDSAF_PRE_WASH_DRENAR;
		}
		else
			Medsaf_alternar_tapa_runcycle();
		break;

	case MEDSAF_PRE_WASH_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_drenaje_timeout_tic = 0;
			medsaf_pre_wash_state = MEDSAF_PRE_WASH_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_PRE_WASH_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_pre_wash_state = MEDSAF_PRE_WASH_FIN;
		}
		break;

	case MEDSAF_PRE_WASH_FIN:
		Medsaf_fsm_wash_init();
		Medsaf_cambiar_estado(MEDSAF_WASH);
		break;

	default:
		Medsaf_detener_por_error("Estado PRE_WASH invalido");
		break;
	}
}

static void Medsaf_fsm_wash_init(void)
{
	medsaf_wash_state = MEDSAF_WASH_INICIO;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_detergente_tic = 0;
	medsaf_wash_tic = 0;
	medsaf_degas_tic = 0;
	medsaf_ultrasonido_total_tic = 0;
	medsaf_ultrasonido_pulso_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	Medsaf_calefactor_monitor_stop();
	medsaf_drenaje_extra_tic = 0;
}

static void Medsaf_fsm_wash_runcycle(void)
{
	switch (medsaf_wash_state)
	{
	case MEDSAF_WASH_INICIO:
		if (!medsaf_mode_config->wash_tic)
		{
			Medsaf_fsm_rinse_init();
			Medsaf_cambiar_estado(MEDSAF_RINSE);
			break;
		}
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		MEDSAF_fsm_on_cold_water();
		MEDSAF_fsm_on_hot_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_wash_state = MEDSAF_WASH_LLENAR_MEDIUM;
		break;

	case MEDSAF_WASH_LLENAR_MEDIUM:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_LOW) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			if (medsaf_mode_config->wash_chemical_ml)
			{
				MEDSAF_fsm_on_detergente();
				medsaf_detergente_tic = MEDSAF_TIME_DETERGENTE;
				medsaf_wash_state = MEDSAF_WASH_DOSIFICAR_DETERGENTE;
			}
			else
				medsaf_wash_state = MEDSAF_WASH_COMPLETAR_LLENADO;
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_WASH_DOSIFICAR_DETERGENTE:
		if (!medsaf_detergente_tic)
		{
			MEDSAF_fsm_off_detergente();
			medsaf_wash_state = MEDSAF_WASH_COMPLETAR_LLENADO;
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_WASH_COMPLETAR_LLENADO:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_HIGH)
		{
			MEDSAF_fsm_off_llenar_bacha();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			medsaf_llenado_timeout_tic = 0;
			medsaf_tapa_tic = 0;

			if (((L1_realTemp + L2_realTemp) / 2.0f) < medsaf_mode_config->wash_temperature_c)
			{
				MEDSAF_fsm_on_calefactor();
				Medsaf_calefactor_monitor_init();
				medsaf_calefaccion_timeout_tic = MEDSAF_TIMEOUT_CALEFACCION;
				medsaf_wash_state = MEDSAF_WASH_CALENTANDO;
			}
			else
				medsaf_wash_state = MEDSAF_WASH_LAVANDO;
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_WASH_CALENTANDO:
		if (((L1_realTemp + L2_realTemp) / 2.0f) >= medsaf_mode_config->wash_temperature_c)
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			medsaf_calefaccion_timeout_tic = 0;
			medsaf_wash_state = MEDSAF_WASH_LAVANDO;
		}
		else
		{
			if (!Medsaf_control_calefaccion(medsaf_mode_config->wash_temperature_c))
				break;
		}
		break;

	case MEDSAF_WASH_LAVANDO:
		if (!medsaf_mode_config->degas_tic)
		{
			medsaf_wash_tic = medsaf_mode_config->wash_tic;
			if (medsaf_wash_tic)
			{
				MEDSAF_fsm_on_ultrasonido();
				medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_WASH_ULTRASONIDO;
			}
			medsaf_wash_state = MEDSAF_WASH_ULTRASONIDO_ON;
			break;
		}
		/* Degas sin recirculacion, tal como indica el manual. */
		MEDSAF_fsm_off_lavado_bomba();
		MEDSAF_SOLIN_TAPA_OFF
		MEDSAF_fsm_on_ultrasonido();
		medsaf_degas_tic = medsaf_mode_config->degas_tic;
		medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_ULTRASONIDO_ON;
		medsaf_wash_state = MEDSAF_WASH_DEGAS_ON;
		break;

	case MEDSAF_WASH_DEGAS_ON:
		if (!medsaf_degas_tic)
		{
			MEDSAF_fsm_off_ultrasonido();
			medsaf_wash_tic = medsaf_mode_config->wash_tic;
			MEDSAF_fsm_on_ultrasonido();
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_WASH_ULTRASONIDO;
			medsaf_wash_state = MEDSAF_WASH_ULTRASONIDO_ON;
		}
		else if (!medsaf_ultrasonido_pulso_tic)
		{
			MEDSAF_fsm_off_ultrasonido();
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_ULTRASONIDO_OFF;
			medsaf_wash_state = MEDSAF_WASH_DEGAS_OFF;
		}
		break;

	case MEDSAF_WASH_DEGAS_OFF:
		if (!medsaf_degas_tic)
		{
			medsaf_wash_tic = medsaf_mode_config->wash_tic;
			MEDSAF_fsm_on_ultrasonido();
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_WASH_ULTRASONIDO;
			medsaf_wash_state = MEDSAF_WASH_ULTRASONIDO_ON;
		}
		else if (!medsaf_ultrasonido_pulso_tic)
		{
			MEDSAF_fsm_on_ultrasonido();
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_ULTRASONIDO_ON;
			medsaf_wash_state = MEDSAF_WASH_DEGAS_ON;
		}
		break;

	case MEDSAF_WASH_ULTRASONIDO_ON:
		if (!medsaf_wash_tic)
		{
			MEDSAF_fsm_off_ultrasonido();
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_wash_state = MEDSAF_WASH_DRENAR;
		}
		else if (!medsaf_ultrasonido_pulso_tic)
		{
			MEDSAF_fsm_off_ultrasonido();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_WASH_LUMEN;
			medsaf_wash_state = MEDSAF_WASH_ULTRASONIDO_OFF;
		}
		break;

	case MEDSAF_WASH_ULTRASONIDO_OFF:
		if (!medsaf_wash_tic)
		{
			MEDSAF_fsm_off_ultrasonido();
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_wash_state = MEDSAF_WASH_DRENAR;
		}
		else if (!medsaf_ultrasonido_pulso_tic)
		{
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_fsm_on_ultrasonido();
			medsaf_ultrasonido_pulso_tic = MEDSAF_TIME_WASH_ULTRASONIDO;
			medsaf_wash_state = MEDSAF_WASH_ULTRASONIDO_ON;
		}
		break;

	case MEDSAF_WASH_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_wash_state = MEDSAF_WASH_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_WASH_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_wash_state = MEDSAF_WASH_FIN;
		}
		break;

	case MEDSAF_WASH_FIN:
		Medsaf_fsm_rinse_init();
		Medsaf_cambiar_estado(MEDSAF_RINSE);
		break;

	default:
		Medsaf_detener_por_error("Estado WASH invalido");
		break;
	}
}

static void Medsaf_fsm_rinse_init(void)
{
	medsaf_rinse_state = MEDSAF_RINSE_INICIO;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	Medsaf_calefactor_monitor_stop();
	medsaf_rinse_tic = 0;
	medsaf_tapa_tic = 0;
	medsaf_drenaje_extra_tic = 0;
}

static void Medsaf_fsm_rinse_runcycle(void)
{
	switch (medsaf_rinse_state)
	{
	case MEDSAF_RINSE_INICIO:
		if (!medsaf_mode_config->rinse_tic)
		{
			Medsaf_fsm_final_rinse_init();
			Medsaf_cambiar_estado(MEDSAF_FINAL_RINSE);
			break;
		}
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		MEDSAF_fsm_on_hot_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_rinse_state = MEDSAF_RINSE_LLENAR_MEDIUM;
		break;

	case MEDSAF_RINSE_LLENAR_MEDIUM:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			MEDSAF_fsm_off_llenar_bacha();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			medsaf_tapa_tic = 0;
			medsaf_llenado_timeout_tic = 0;

			if (((L1_realTemp + L2_realTemp) / 2.0f) < medsaf_mode_config->rinse_temperature_c)
			{
				MEDSAF_fsm_on_calefactor();
				Medsaf_calefactor_monitor_init();
				medsaf_calefaccion_timeout_tic = MEDSAF_TIMEOUT_CALEFACCION;
				medsaf_rinse_state = MEDSAF_RINSE_CALENTANDO;
			}
			else
			{
				MEDSAF_SOLIN_TAPA_ON
				medsaf_tapa_tic = MEDSAF_TIME_TAPA_SPRAY;
				medsaf_rinse_tic = medsaf_mode_config->rinse_tic;
				medsaf_rinse_state = MEDSAF_RINSE_LAVANDO;
			}
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_RINSE_COMPLETAR_LLENADO:
		/* Conservado por compatibilidad; el llenado actual termina en MEDIUM. */
		medsaf_rinse_state = MEDSAF_RINSE_CALENTANDO;
		break;

	case MEDSAF_RINSE_CALENTANDO:
		if (((L1_realTemp + L2_realTemp) / 2.0f) >= medsaf_mode_config->rinse_temperature_c)
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			MEDSAF_SOLIN_TAPA_ON
			medsaf_tapa_tic = MEDSAF_TIME_TAPA_SPRAY;
			medsaf_calefaccion_timeout_tic = 0;
			medsaf_rinse_tic = medsaf_mode_config->rinse_tic;
			medsaf_rinse_state = MEDSAF_RINSE_LAVANDO;
		}
		else
		{
			if (!Medsaf_control_calefaccion(medsaf_mode_config->rinse_temperature_c))
				break;
		}
		break;

	case MEDSAF_RINSE_LAVANDO:
		if (!medsaf_rinse_tic)
		{
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_rinse_state = MEDSAF_RINSE_DRENAR;
		}
		else
			Medsaf_alternar_tapa_runcycle();
		break;

	case MEDSAF_RINSE_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_rinse_state = MEDSAF_RINSE_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_RINSE_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_rinse_state = MEDSAF_RINSE_FIN;
		}
		break;

	case MEDSAF_RINSE_FIN:
		Medsaf_fsm_final_rinse_init();
		Medsaf_cambiar_estado(MEDSAF_FINAL_RINSE);
		break;

	default:
		Medsaf_detener_por_error("Estado RINSE invalido");
		break;
	}
}

static void Medsaf_fsm_final_rinse_init(void)
{
	medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_INICIO;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_final_rinse_tic = 0;
	medsaf_drenaje_extra_tic = 0;
}

static void Medsaf_fsm_final_rinse_runcycle(void)
{
	switch (medsaf_final_rinse_state)
	{
	case MEDSAF_FINAL_RINSE_INICIO:
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		MEDSAF_fsm_on_hot_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_LLENAR_MEDIUM;
		break;

	case MEDSAF_FINAL_RINSE_LLENAR_MEDIUM:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			MEDSAF_fsm_off_llenar_bacha();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_ON
			medsaf_llenado_timeout_tic = 0;
			medsaf_final_rinse_tic = MEDSAF_TIME_FINAL_RINSE;
			medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_RECIRCULANDO;
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_FINAL_RINSE_COMPLETAR_LLENADO:
		/* Conservado por compatibilidad; P1 trabaja al nivel minimo. */
		medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_RECIRCULANDO;
		break;

	case MEDSAF_FINAL_RINSE_RECIRCULANDO:
		if (!medsaf_final_rinse_tic)
		{
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_DRENAR;
		}
		break;

	case MEDSAF_FINAL_RINSE_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_FINAL_RINSE_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_final_rinse_state = MEDSAF_FINAL_RINSE_FIN;
		}
		break;

	case MEDSAF_FINAL_RINSE_FIN:
		Medsaf_fsm_disinfection_init();
		Medsaf_cambiar_estado(MEDSAF_DISINFECTION);
		break;

	default:
		Medsaf_detener_por_error("Estado FINAL_RINSE invalido");
		break;
	}
}

static void Medsaf_fsm_disinfection_init(void)
{
	medsaf_disinfection_state = MEDSAF_DISINFECTION_INICIO;
	medsaf_disinfection_tic = 0;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_drenaje_extra_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	Medsaf_calefactor_monitor_stop();
}

static void Medsaf_fsm_disinfection_runcycle(void)
{
	float medsaf_temperatura;
	float medsaf_temperatura_objetivo;
	uint32_t medsaf_tiempo_desinfeccion;

	medsaf_temperatura = (L1_realTemp + L2_realTemp) / 2.0f;
	medsaf_temperatura_objetivo = medsaf_mode_config->disinfection_temperature_c;
	medsaf_tiempo_desinfeccion = medsaf_mode_config->disinfection_tic;

	switch (medsaf_disinfection_state)
	{
	case MEDSAF_DISINFECTION_INICIO:
		if (!medsaf_tiempo_desinfeccion)
		{
			Medsaf_fsm_cooling_init();
			medsaf_cooling_timeout_tic = MEDSAF_TIMEOUT_COOLING;
			Medsaf_cambiar_estado(MEDSAF_COOLING);
			break;
		}
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		if (medsaf_temperatura_objetivo > 0.0f)
			MEDSAF_fsm_on_hot_water();
		else
			MEDSAF_fsm_on_cold_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_disinfection_state = MEDSAF_DISINFECTION_LLENAR;
		break;

	case MEDSAF_DISINFECTION_LLENAR:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			MEDSAF_fsm_off_llenar_bacha();
			MEDSAF_fsm_on_lavado_bomba();
			MEDSAF_SOLIN_TAPA_ON
			medsaf_llenado_timeout_tic = 0;
			if (medsaf_temperatura_objetivo > 0.0f)
			{
				MEDSAF_fsm_on_calefactor();
				Medsaf_calefactor_monitor_init();
				medsaf_calefaccion_timeout_tic = MEDSAF_TIMEOUT_DISINFECTION_HEATING;
				medsaf_disinfection_state = MEDSAF_DISINFECTION_CALENTANDO;
			}
			else
			{
				medsaf_disinfection_tic = medsaf_tiempo_desinfeccion;
				medsaf_disinfection_state = MEDSAF_DISINFECTION_RECIRCULANDO;
			}
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_DISINFECTION_CALENTANDO:
		if (medsaf_temperatura >= medsaf_temperatura_objetivo)
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			medsaf_calefaccion_timeout_tic = 0;
			medsaf_disinfection_tic = medsaf_tiempo_desinfeccion;
			medsaf_disinfection_state = MEDSAF_DISINFECTION_RECIRCULANDO;
		}
		else if (!Medsaf_control_calefaccion(medsaf_temperatura_objetivo))
			break;
		break;

	case MEDSAF_DISINFECTION_RECIRCULANDO:
		if ((medsaf_temperatura_objetivo > 0.0f) &&
			((L1_realTemp > (medsaf_temperatura_objetivo + MEDSAF_MARGEN_SOBRETEMPERATURA)) ||
			(L2_realTemp > (medsaf_temperatura_objetivo + MEDSAF_MARGEN_SOBRETEMPERATURA))))
		{
			medsaf_error_sobretemperatura = 1;
			Medsaf_detener_por_error("Sobretemperatura desinfeccion");
			break;
		}

		if ((medsaf_temperatura_objetivo > 0.0f) &&
			(medsaf_temperatura <
			(medsaf_temperatura_objetivo - MEDSAF_HISTERESIS_DISINFECTION)))
		{
			if (!medsaf_calefactor_monitor.activo)
			{
				MEDSAF_fsm_on_calefactor();
				Medsaf_calefactor_monitor_init();
				medsaf_calefaccion_timeout_tic = MEDSAF_TIMEOUT_DISINFECTION_HEATING;
			}

			if (!Medsaf_control_calefaccion(medsaf_temperatura_objetivo))
				break;
		}
		else if (!medsaf_disinfection_tic)
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			MEDSAF_fsm_off_lavado_bomba();
			MEDSAF_SOLIN_TAPA_OFF
			MEDSAF_fsm_on_drenar_bacha();
			medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
			medsaf_disinfection_state = MEDSAF_DISINFECTION_DRENAR;
		}
		else
		{
			MEDSAF_fsm_off_calefactor();
			Medsaf_calefactor_monitor_stop();
			medsaf_calefaccion_timeout_tic = 0;
		}
		break;

	case MEDSAF_DISINFECTION_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_disinfection_state = MEDSAF_DISINFECTION_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_DISINFECTION_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_disinfection_state = MEDSAF_DISINFECTION_FIN;
		}
		break;

	case MEDSAF_DISINFECTION_FIN:
		Medsaf_fsm_cooling_init();
		medsaf_cooling_timeout_tic = MEDSAF_TIMEOUT_COOLING;
		Medsaf_cambiar_estado(MEDSAF_COOLING);
		break;

	default:
		Medsaf_detener_por_error("Estado DISINFECTION invalido");
		break;
	}
}

static void Medsaf_fsm_cooling_init(void)
{
	medsaf_cooling_state = MEDSAF_COOLING_INICIO;
	medsaf_cooling_tic = 0;
	medsaf_cooling_timeout_tic = 0;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_drenaje_extra_tic = 0;
}

static void Medsaf_fsm_cooling_runcycle(void)
{
	switch (medsaf_cooling_state)
	{
	case MEDSAF_COOLING_INICIO:
		MEDSAF_fsm_off_sistema();
		MEDSAF_PUERTA_OFF
		MEDSAF_fsm_on_cold_water();
		medsaf_llenado_timeout_tic = MEDSAF_TIMEOUT_LLENADO;
		medsaf_cooling_state = MEDSAF_COOLING_LLENAR_MEDIUM;
		break;

	case MEDSAF_COOLING_LLENAR_MEDIUM:
		if ((medsaf_nivel_bacha == MEDSAF_BACHA_MEDIUM) ||
			(medsaf_nivel_bacha == MEDSAF_BACHA_HIGH))
		{
			MEDSAF_fsm_off_llenar_bacha();
			medsaf_llenado_timeout_tic = 0;
			medsaf_cooling_state = MEDSAF_COOLING_ESPERANDO;
		}
		else
			Medsaf_control_timeout_llenado();
		break;

	case MEDSAF_COOLING_ESPERANDO:
		if ((L1_realTemp <= 0.0f) || (L2_realTemp <= 0.0f))
		{
			medsaf_error_temperatura = 1;
			Medsaf_detener_por_error("Falla sensor temperatura");
			break;
		}

		MEDSAF_fsm_on_drenar_bacha();
		medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
		if ((((L1_realTemp + L2_realTemp) / 2.0f) <= MEDSAF_TEMP_COOLING) ||
			(!medsaf_cooling_timeout_tic))
			medsaf_cooling_state = MEDSAF_COOLING_DRENAJE_FINAL;
		else
			medsaf_cooling_state = MEDSAF_COOLING_DRENAR;
		break;

	case MEDSAF_COOLING_DRENAR:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_drenaje_timeout_tic = 0;
			medsaf_cooling_state = MEDSAF_COOLING_INICIO;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_COOLING_DRENAJE_FINAL:
		if (medsaf_nivel_bacha == MEDSAF_BACHA_EMPTY)
		{
			medsaf_drenaje_timeout_tic = 0;
			medsaf_drenaje_extra_tic = MEDSAF_TIME_DRENAJE_EXTRA;
			medsaf_cooling_state = MEDSAF_COOLING_DRENAJE_EXTRA;
		}
		else
			Medsaf_control_timeout_drenaje();
		break;

	case MEDSAF_COOLING_DRENAJE_EXTRA:
		if (!medsaf_drenaje_extra_tic)
		{
			MEDSAF_fsm_off_drenar_bacha();
			medsaf_cooling_state = MEDSAF_COOLING_FIN;
		}
		break;

	case MEDSAF_COOLING_FIN:
		medsaf_cooling_timeout_tic = 0;
		MEDSAF_fsm_off_sistema();
		medsaf_ciclo_en_curso = 0;
		Medsaf_puerta_desbloquear_si_segura();
		Medsaf_ticket_finalizar("OK");
		Medsaf_cambiar_estado(MEDSAF_END);
		Nextion_ChangeState(REPRO1, Finalizado_NextionState);
		Nextion_SetButton_vis(REPRO1, Boton2_NextionButtons, Ocultar_NextionButtons);
		Nextion_SetButton_vis(REPRO1, Boton1_NextionButtons, Mostrar_NextionButtons);
		enqueue_nextion_command("data.L1_state.txt=\"END\"");
		enqueue_nextion_command("data.L1_substate.txt=\"FINALIZADO\"");
		Medsaf_buzzer_fin_init();
		medsaf_fsm_enable = 0;
		break;

	default:
		Medsaf_detener_por_error("Estado COOLING invalido");
		break;
	}
}

static const char *Medsaf_get_state_text(void)
{
	switch (medsaf_state)
	{
	case MEDSAF_INIT: return "INIT";
	case MEDSAF_PREPARE_TANK: return "PREPARE_TANK";
	case MEDSAF_PRE_WASH: return "PRE_WASH";
	case MEDSAF_WASH: return "WASH";
	case MEDSAF_RINSE: return "RINSE";
	case MEDSAF_FINAL_RINSE: return "FINAL_RINSE";
	case MEDSAF_DISINFECTION: return "DISINFECTION";
	case MEDSAF_COOLING: return "COOLING";
	case MEDSAF_FINALIZAR_MANUAL: return "FINALIZANDO_MANUAL";
	case MEDSAF_END: return "END";
	default: return "ESTADO_INVALIDO";
	}
}

static const char *Medsaf_get_nextion_modo_text(void)
{
	switch (medsaf_state)
	{
	case MEDSAF_INIT: return "Iniciando lavado...";
	case MEDSAF_PREPARE_TANK: return "Preparando bacha...";
	case MEDSAF_PRE_WASH: return "Prelavado en curso...";
	case MEDSAF_WASH: return "Lavado en curso...";
	case MEDSAF_RINSE: return "Enjuagando...";
	case MEDSAF_FINAL_RINSE: return "Enjuague final...";
	case MEDSAF_DISINFECTION: return "Desinfeccion...";
	case MEDSAF_COOLING: return "Enfriando...";
	case MEDSAF_FINALIZAR_MANUAL: return "Finalizando...";
	case MEDSAF_END: return "Finalizado";
	default: return "Estado invalido";
	}
}

static const char *Medsaf_get_substate_text(void)
{
	if (medsaf_error_detergente)
		return "ERROR_FALTA_DETERGENTE";
	if (medsaf_error_puerta)
		return "ERROR_PUERTA_ABIERTA";
	if (medsaf_error_nivel_maximo)
		return "ERROR_NIVEL_MAXIMO";
	if (medsaf_error_nivel_bacha)
		return "ERROR_SENSOR_NIVEL";
	if (medsaf_error_llenado_timeout)
		return "ERROR_TIMEOUT_LLENADO";
	if (medsaf_error_drenaje_timeout)
		return "ERROR_TIMEOUT_DRENAJE";
	if (medsaf_error_calefaccion_timeout)
		return "ERROR_TIMEOUT_CALEFACCION";
	if (medsaf_error_calefactor)
		return "ERROR_CALEFACTOR";
	if (medsaf_error_termocuplas)
		return "ERROR_TERMOCUPLAS";
	if (medsaf_error_sobretemperatura)
		return "ERROR_SOBRETEMPERATURA";
	if (medsaf_error_temperatura)
		return "ERROR_SENSOR_TEMPERATURA";
	if (medsaf_fsm_paused)
		return "PAUSADO";
	if (medsaf_state == MEDSAF_END)
		return "FINALIZADO";
	if (medsaf_state == MEDSAF_FINALIZAR_MANUAL)
	{
		switch (medsaf_finish_state)
		{
		case MEDSAF_FINISH_DRENAR: return "FINALIZAR_DRENAR";
		case MEDSAF_FINISH_DRENAJE_EXTRA: return "FINALIZAR_DRENAJE_EXTRA";
		case MEDSAF_FINISH_FIN: return "FINALIZAR_FIN";
		default: return "FINALIZAR_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_PRE_WASH)
	{
		switch (medsaf_pre_wash_state)
		{
		case MEDSAF_PRE_WASH_INICIO: return "PRE_WASH_INICIO";
		case MEDSAF_PRE_WASH_LLENAR_FRIA: return "PRE_WASH_LLENAR_FRIA";
		case MEDSAF_PRE_WASH_COMPLETAR_LLENADO: return "PRE_WASH_COMPLETAR_LLENADO";
		case MEDSAF_PRE_WASH_CALENTANDO: return "PRE_WASH_CALENTANDO";
		case MEDSAF_PRE_WASH_LAVANDO: return "PRE_WASH_LAVANDO";
		case MEDSAF_PRE_WASH_DRENAR: return "PRE_WASH_DRENAR";
		case MEDSAF_PRE_WASH_DRENAJE_EXTRA: return "PRE_WASH_DRENAJE_EXTRA";
		case MEDSAF_PRE_WASH_FIN: return "PRE_WASH_FIN";
		default: return "PRE_WASH_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_PREPARE_TANK)
	{
		switch (medsaf_prepare_tank_state)
		{
		case MEDSAF_PREPARE_TANK_INICIO: return "PREPARE_TANK_INICIO";
		case MEDSAF_PREPARE_TANK_DRENAR: return "PREPARE_TANK_DRENAR";
		case MEDSAF_PREPARE_TANK_DRENAJE_EXTRA: return "PREPARE_TANK_DRENAJE_EXTRA";
		case MEDSAF_PREPARE_TANK_FIN: return "PREPARE_TANK_FIN";
		default: return "PREPARE_TANK_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_WASH)
	{
		switch (medsaf_wash_state)
		{
		case MEDSAF_WASH_INICIO: return "WASH_INICIO";
		case MEDSAF_WASH_LLENAR_MEDIUM: return "WASH_LLENAR_MEDIUM";
		case MEDSAF_WASH_DOSIFICAR_DETERGENTE: return "WASH_DOSIFICAR_DETERGENTE";
		case MEDSAF_WASH_COMPLETAR_LLENADO: return "WASH_COMPLETAR_LLENADO";
		case MEDSAF_WASH_CALENTANDO: return "WASH_CALENTANDO";
		case MEDSAF_WASH_LAVANDO: return "WASH_LAVANDO";
		case MEDSAF_WASH_DEGAS_ON: return "WASH_DEGAS_ON";
		case MEDSAF_WASH_DEGAS_OFF: return "WASH_DEGAS_OFF";
		case MEDSAF_WASH_ULTRASONIDO_ON: return "WASH_ULTRASONIDO_ON";
		case MEDSAF_WASH_ULTRASONIDO_OFF: return "WASH_ULTRASONIDO_OFF";
		case MEDSAF_WASH_DRENAR: return "WASH_DRENAR";
		case MEDSAF_WASH_DRENAJE_EXTRA: return "WASH_DRENAJE_EXTRA";
		case MEDSAF_WASH_FIN: return "WASH_FIN";
		default: return "WASH_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_RINSE)
	{
		switch (medsaf_rinse_state)
		{
		case MEDSAF_RINSE_INICIO: return "RINSE_INICIO";
		case MEDSAF_RINSE_LLENAR_MEDIUM: return "RINSE_LLENAR_MEDIUM";
		case MEDSAF_RINSE_COMPLETAR_LLENADO: return "RINSE_COMPLETAR_LLENADO";
		case MEDSAF_RINSE_CALENTANDO: return "RINSE_CALENTANDO";
		case MEDSAF_RINSE_LAVANDO: return "RINSE_LAVANDO";
		case MEDSAF_RINSE_DRENAR: return "RINSE_DRENAR";
		case MEDSAF_RINSE_DRENAJE_EXTRA: return "RINSE_DRENAJE_EXTRA";
		case MEDSAF_RINSE_FIN: return "RINSE_FIN";
		default: return "RINSE_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_FINAL_RINSE)
	{
		switch (medsaf_final_rinse_state)
		{
		case MEDSAF_FINAL_RINSE_INICIO: return "FINAL_RINSE_INICIO";
		case MEDSAF_FINAL_RINSE_LLENAR_MEDIUM: return "FINAL_RINSE_LLENAR_MEDIUM";
		case MEDSAF_FINAL_RINSE_COMPLETAR_LLENADO: return "FINAL_RINSE_COMPLETAR_LLENADO";
		case MEDSAF_FINAL_RINSE_RECIRCULANDO: return "FINAL_RINSE_RECIRCULANDO";
		case MEDSAF_FINAL_RINSE_DRENAR: return "FINAL_RINSE_DRENAR";
		case MEDSAF_FINAL_RINSE_DRENAJE_EXTRA: return "FINAL_RINSE_DRENAJE_EXTRA";
		case MEDSAF_FINAL_RINSE_FIN: return "FINAL_RINSE_FIN";
		default: return "FINAL_RINSE_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_DISINFECTION)
	{
		switch (medsaf_disinfection_state)
		{
		case MEDSAF_DISINFECTION_INICIO: return "DISINFECTION_INICIO";
		case MEDSAF_DISINFECTION_LLENAR: return "DISINFECTION_LLENAR";
		case MEDSAF_DISINFECTION_CALENTANDO: return "DISINFECTION_CALENTANDO";
		case MEDSAF_DISINFECTION_RECIRCULANDO: return "DISINFECTION_RECIRCULANDO";
		case MEDSAF_DISINFECTION_DRENAR: return "DISINFECTION_DRENAR";
		case MEDSAF_DISINFECTION_DRENAJE_EXTRA: return "DISINFECTION_DRENAJE_EXTRA";
		case MEDSAF_DISINFECTION_FIN: return "DISINFECTION_FIN";
		default: return "DISINFECTION_ESTADO_INVALIDO";
		}
	}

	if (medsaf_state == MEDSAF_COOLING)
	{
		switch (medsaf_cooling_state)
		{
		case MEDSAF_COOLING_INICIO: return "COOLING_INICIO";
		case MEDSAF_COOLING_LLENAR_MEDIUM: return "COOLING_LLENAR_MEDIUM";
		case MEDSAF_COOLING_ESPERANDO: return "COOLING_ESPERANDO";
		case MEDSAF_COOLING_DRENAR: return "COOLING_DRENAR";
		case MEDSAF_COOLING_DRENAJE_FINAL: return "COOLING_DRENAJE_FINAL";
		case MEDSAF_COOLING_DRENAJE_EXTRA: return "COOLING_DRENAJE_EXTRA";
		case MEDSAF_COOLING_FIN: return "COOLING_FIN";
		default: return "COOLING_ESTADO_INVALIDO";
		}
	}

	return Medsaf_get_state_text();
}

void Medsaf_actualizar_nivel_bacha(void)
{
	MEDSAF_NIVEL_BACHA_T medsaf_nivel_crudo;
	uint32_t medsaf_ahora = HAL_GetTick();

	if (!MEDSAF_NIVEL_BACHA_BAJO && !MEDSAF_NIVEL_BACHA_MEDIO &&
		!MEDSAF_NIVEL_BACHA_ALTO && !MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_EMPTY;
	}
	else if (MEDSAF_NIVEL_BACHA_BAJO && !MEDSAF_NIVEL_BACHA_MEDIO &&
			 !MEDSAF_NIVEL_BACHA_ALTO && !MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_LOW;
	}
	else if (MEDSAF_NIVEL_BACHA_BAJO && MEDSAF_NIVEL_BACHA_MEDIO &&
			 !MEDSAF_NIVEL_BACHA_ALTO && !MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_MEDIUM;
	}
	else if (MEDSAF_NIVEL_BACHA_BAJO && MEDSAF_NIVEL_BACHA_MEDIO &&
			 MEDSAF_NIVEL_BACHA_ALTO && !MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_HIGH;
	}
	else if (MEDSAF_NIVEL_BACHA_BAJO && MEDSAF_NIVEL_BACHA_MEDIO &&
			 MEDSAF_NIVEL_BACHA_ALTO && MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_FULL;
	}
	else
	{
		medsaf_nivel_crudo = MEDSAF_BACHA_NIVEL_ERROR;
	}

	/*
	 * Una combinacion fuera de orden (salpicadura, gota, ruido en la trama RS485)
	 * solo se acepta como error si se mantiene MEDSAF_TIME_CONFIRMA_NIVEL_INVALIDO.
	 * Mientras tanto se conserva el ultimo nivel valido.
	 */
	if (medsaf_nivel_crudo != MEDSAF_BACHA_NIVEL_ERROR)
	{
		medsaf_nivel_invalido_pendiente = 0;
		medsaf_nivel_bacha = medsaf_nivel_crudo;
	}
	else if (!medsaf_nivel_invalido_pendiente)
	{
		medsaf_nivel_invalido_pendiente = 1;
		medsaf_nivel_invalido_desde = medsaf_ahora;
	}
	else if ((medsaf_ahora - medsaf_nivel_invalido_desde) >=
			 MEDSAF_TIME_CONFIRMA_NIVEL_INVALIDO)
	{
		medsaf_nivel_bacha = MEDSAF_BACHA_NIVEL_ERROR;
	}

	/* El sensor MAXIMO es de seguridad: confirmacion corta. */
	if (!MEDSAF_NIVEL_BACHA_MAXIMO)
	{
		medsaf_maximo_pendiente = 0;
		medsaf_maximo_confirmado = 0;
	}
	else if (!medsaf_maximo_pendiente)
	{
		medsaf_maximo_pendiente = 1;
		medsaf_maximo_desde = medsaf_ahora;
	}
	else if ((medsaf_ahora - medsaf_maximo_desde) >=
			 MEDSAF_TIME_CONFIRMA_NIVEL_MAXIMO)
	{
		medsaf_maximo_confirmado = 1;
	}
}

MEDSAF_NIVEL_BACHA_T Medsaf_get_nivel_bacha(void)
{
	return medsaf_nivel_bacha;
}

void Medsaf_fsm_init(void)
{
	medsaf_mode_config = Medsaf_get_mode_config(medsaf_programa, medsaf_modo);
	medsaf_state = MEDSAF_INIT;
	medsaf_proximo_state = MEDSAF_INIT;
	medsaf_fsm_enable = 1;
	medsaf_fsm_paused = 0;
	medsaf_error_puerta = 0;
	medsaf_pausa_por_puerta = 0;
	medsaf_puerta_cierre_confirmando = 0;
	medsaf_reanudacion_manual_pendiente = 0;
	medsaf_puerta_cerrada_tic = 0;
	medsaf_error_nivel_maximo = 0;
	medsaf_error_nivel_bacha = 0;
	medsaf_error_llenado_timeout = 0;
	medsaf_error_drenaje_timeout = 0;
	medsaf_error_calefaccion_timeout = 0;
	medsaf_error_calefactor = 0;
	medsaf_error_termocuplas = 0;
	medsaf_error_sobretemperatura = 0;
	medsaf_error_temperatura = 0;
	medsaf_error_detergente = 0;
	if (!medsaf_mode_config)
	{
		medsaf_ciclo_en_curso = 0;
		medsaf_fsm_enable = 0;
		Nextion_Error(REPRO1, "Programa Medisafe invalido");
		return;
	}
	medsaf_ciclo_en_curso = 1;
	medsaf_sendstate_tic = 0;
	Medsaf_buzzer_off();
	Medsaf_fsm_prepare_tank_init();
	Medsaf_fsm_pre_wash_init();
	Medsaf_fsm_wash_init();
	Medsaf_fsm_rinse_init();
	Medsaf_fsm_final_rinse_init();
	Medsaf_fsm_disinfection_init();
	Medsaf_fsm_cooling_init();
	medsaf_buzzer_substate_anterior = Medsaf_get_substate_key();

	MEDSAF_fsm_off_sistema();
	/* El sensor es valido con la traba energizada: bloquear antes de verificar. */
	MEDSAF_PUERTA_OFF
	medsaf_traba_puerta_tic = MEDSAF_TIME_TRABA_PUERTA;
	Medsaf_actualizar_nivel_bacha();
	Medsaf_control_nivel_maximo();
}

MEDSAF_FSM_STATES_T Medsaf_fsm_get_state(void)
{
	return medsaf_state;
}

MEDSAF_PREPARE_TANK_STATES_T Medsaf_fsm_get_prepare_tank_state(void)
{
	return medsaf_prepare_tank_state;
}

MEDSAF_PRE_WASH_STATES_T Medsaf_fsm_get_pre_wash_state(void)
{
	return medsaf_pre_wash_state;
}

MEDSAF_WASH_STATES_T Medsaf_fsm_get_wash_state(void)
{
	return medsaf_wash_state;
}

MEDSAF_RINSE_STATES_T Medsaf_fsm_get_rinse_state(void)
{
	return medsaf_rinse_state;
}

MEDSAF_FINAL_RINSE_STATES_T Medsaf_fsm_get_final_rinse_state(void)
{
	return medsaf_final_rinse_state;
}

MEDSAF_DISINFECTION_STATES_T Medsaf_fsm_get_disinfection_state(void)
{
	return medsaf_disinfection_state;
}

MEDSAF_COOLING_STATES_T Medsaf_fsm_get_cooling_state(void)
{
	return medsaf_cooling_state;
}

void Medsaf_fsm_pause(void)
{
	uint8_t medsaf_i;

	if (!medsaf_fsm_enable || medsaf_fsm_paused ||
		(medsaf_state == MEDSAF_END))
		return;

	for (medsaf_i = 0; medsaf_i < 16; medsaf_i++)
		medsaf_salidas_pausa[medsaf_i] = rm_output1[medsaf_i];

	medsaf_pre_wash_tic_pausa = medsaf_pre_wash_tic;
	medsaf_tapa_tic_pausa = medsaf_tapa_tic;
	medsaf_drenaje_extra_tic_pausa = medsaf_drenaje_extra_tic;
	medsaf_llenado_timeout_tic_pausa = medsaf_llenado_timeout_tic;
	medsaf_drenaje_timeout_tic_pausa = medsaf_drenaje_timeout_tic;
	medsaf_detergente_tic_pausa = medsaf_detergente_tic;
	medsaf_wash_tic_pausa = medsaf_wash_tic;
	medsaf_degas_tic_pausa = medsaf_degas_tic;
	medsaf_ultrasonido_total_tic_pausa = medsaf_ultrasonido_total_tic;
	medsaf_ultrasonido_pulso_tic_pausa = medsaf_ultrasonido_pulso_tic;
	medsaf_calefaccion_timeout_tic_pausa = medsaf_calefaccion_timeout_tic;
	medsaf_calefactor_control_tic_pausa = medsaf_calefactor_control_tic;
	medsaf_calefactor_muestra_tic_pausa = medsaf_calefactor_muestra_tic;
	medsaf_rinse_tic_pausa = medsaf_rinse_tic;
	medsaf_final_rinse_tic_pausa = medsaf_final_rinse_tic;
	medsaf_disinfection_tic_pausa = medsaf_disinfection_tic;
	medsaf_cooling_tic_pausa = medsaf_cooling_tic;
	medsaf_cooling_timeout_tic_pausa = medsaf_cooling_timeout_tic;
	medsaf_pre_wash_tic = 0;
	medsaf_tapa_tic = 0;
	medsaf_drenaje_extra_tic = 0;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_detergente_tic = 0;
	medsaf_wash_tic = 0;
	medsaf_degas_tic = 0;
	medsaf_ultrasonido_total_tic = 0;
	medsaf_ultrasonido_pulso_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	medsaf_calefactor_control_tic = 0;
	medsaf_calefactor_muestra_tic = 0;
	medsaf_rinse_tic = 0;
	medsaf_final_rinse_tic = 0;
	medsaf_disinfection_tic = 0;
	medsaf_cooling_tic = 0;
	medsaf_cooling_timeout_tic = 0;
	medsaf_fsm_enable = 0;
	medsaf_fsm_paused = 1;
	MEDSAF_fsm_off_sistema();
	fsm_off_buzzer();
	if (!medsaf_pausa_por_puerta)
	{
		Medsaf_puerta_desbloquear_si_segura();
		Nextion_ChangeState(REPRO1, Pausado_NextionState);
	}
}

void Medsaf_fsm_continue(void)
{
	uint8_t medsaf_i;

	if (!medsaf_fsm_paused ||
		medsaf_error_nivel_maximo || medsaf_error_nivel_bacha ||
		medsaf_error_llenado_timeout || medsaf_error_drenaje_timeout ||
		medsaf_error_calefaccion_timeout || medsaf_error_sobretemperatura ||
		medsaf_error_calefactor ||
		medsaf_error_termocuplas ||
		medsaf_error_temperatura ||
		MEDSAF_NIVEL_BACHA_MAXIMO)
		return;

	/* Al reanudar manualmente, bloquear primero y esperar que actue la traba. */
	if (!medsaf_pausa_por_puerta && !medsaf_reanudacion_manual_pendiente)
	{
		MEDSAF_PUERTA_OFF
		medsaf_traba_puerta_tic = MEDSAF_TIME_TRABA_PUERTA;
		medsaf_reanudacion_manual_pendiente = 1;
		return;
	}

	if (medsaf_error_puerta || !MEDSAF_SENSOR_PUERTA)
		return;

	for (medsaf_i = 0; medsaf_i < 16; medsaf_i++)
		rm_output1[medsaf_i] = medsaf_salidas_pausa[medsaf_i];

	medsaf_pre_wash_tic = medsaf_pre_wash_tic_pausa;
	medsaf_tapa_tic = medsaf_tapa_tic_pausa;
	medsaf_drenaje_extra_tic = medsaf_drenaje_extra_tic_pausa;
	medsaf_llenado_timeout_tic = medsaf_llenado_timeout_tic_pausa;
	medsaf_drenaje_timeout_tic = medsaf_drenaje_timeout_tic_pausa;
	medsaf_detergente_tic = medsaf_detergente_tic_pausa;
	medsaf_wash_tic = medsaf_wash_tic_pausa;
	medsaf_degas_tic = medsaf_degas_tic_pausa;
	medsaf_ultrasonido_total_tic = medsaf_ultrasonido_total_tic_pausa;
	medsaf_ultrasonido_pulso_tic = medsaf_ultrasonido_pulso_tic_pausa;
	medsaf_calefaccion_timeout_tic = medsaf_calefaccion_timeout_tic_pausa;
	medsaf_calefactor_control_tic = medsaf_calefactor_control_tic_pausa;
	medsaf_calefactor_muestra_tic = medsaf_calefactor_muestra_tic_pausa;
	medsaf_rinse_tic = medsaf_rinse_tic_pausa;
	medsaf_final_rinse_tic = medsaf_final_rinse_tic_pausa;
	medsaf_disinfection_tic = medsaf_disinfection_tic_pausa;
	medsaf_cooling_tic = medsaf_cooling_tic_pausa;
	medsaf_cooling_timeout_tic = medsaf_cooling_timeout_tic_pausa;
	medsaf_reanudacion_manual_pendiente = 0;
	medsaf_fsm_paused = 0;
	medsaf_fsm_enable = 1;
	Nextion_ChangeState(REPRO1, Lavando_NextionState);
}

void Medsaf_fsm_finish(void)
{
	if ((!medsaf_ticket_activo && !medsaf_fsm_enable && !medsaf_fsm_paused) ||
		(medsaf_state == MEDSAF_END) ||
		(medsaf_state == MEDSAF_FINALIZAR_MANUAL))
		return;

	MEDSAF_fsm_off_sistema();
	Medsaf_buzzer_off();
	medsaf_pre_wash_tic = 0;
	medsaf_tapa_tic = 0;
	medsaf_drenaje_extra_tic = 0;
	medsaf_llenado_timeout_tic = 0;
	medsaf_drenaje_timeout_tic = 0;
	medsaf_detergente_tic = 0;
	medsaf_wash_tic = 0;
	medsaf_degas_tic = 0;
	medsaf_ultrasonido_total_tic = 0;
	medsaf_ultrasonido_pulso_tic = 0;
	medsaf_calefaccion_timeout_tic = 0;
	Medsaf_calefactor_monitor_stop();
	medsaf_rinse_tic = 0;
	medsaf_final_rinse_tic = 0;
	medsaf_disinfection_tic = 0;
	medsaf_cooling_tic = 0;
	medsaf_cooling_timeout_tic = 0;
	medsaf_fsm_paused = 0;
	medsaf_fsm_enable = 1;
	medsaf_finish_state = MEDSAF_FINISH_DRENAR;
	medsaf_drenaje_timeout_tic = MEDSAF_TIMEOUT_DRENAJE;
	MEDSAF_fsm_on_drenar_bacha();
	Medsaf_cambiar_estado(MEDSAF_FINALIZAR_MANUAL);
	enqueue_nextion_command("data.L1_on_modo.txt=\"Finalizando...\"");
	Nextion_SetButton_vis(REPRO1, Boton2_NextionButtons, Ocultar_NextionButtons);
}

void Medsaf_sendstate_runcycle(void)
{
	char medsaf_buffer[100];

	if (medsaf_sendstate_tic)
		return;

	medsaf_sendstate_tic = MEDSAF_TIME_SENDSTATE;
	snprintf(medsaf_buffer, sizeof(medsaf_buffer),
			 "data.L1_on_modo.txt=\"%s\"", Medsaf_get_nextion_modo_text());
	enqueue_nextion_command(medsaf_buffer);
	snprintf(medsaf_buffer, sizeof(medsaf_buffer),
			 "data.L1_state.txt=\"%s\"", Medsaf_get_state_text());
	enqueue_nextion_command(medsaf_buffer);
	snprintf(medsaf_buffer, sizeof(medsaf_buffer),
			 "data.L1_substate.txt=\"%s\"", Medsaf_get_substate_text());
	enqueue_nextion_command(medsaf_buffer);
}

void Medsaf_Nextion_Send_NivelBacha(void)
{
	switch (medsaf_nivel_bacha)
	{
	case MEDSAF_BACHA_EMPTY:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"empty\"");
		break;
	case MEDSAF_BACHA_LOW:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"low\"");
		break;
	case MEDSAF_BACHA_MEDIUM:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"medium\"");
		break;
	case MEDSAF_BACHA_HIGH:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"high\"");
		break;
	case MEDSAF_BACHA_FULL:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"full\"");
		break;
	case MEDSAF_BACHA_NIVEL_ERROR:
		enqueue_nextion_command("data.L1_nivel_bacha.txt=\"error\"");
		break;
	default:
		break;
	}
}

void Medsaf_fsm_runcycle(void)
{
	Medsaf_buzzer_runcycle();
	Medsaf_actualizar_nivel_bacha();

	if (!Medsaf_control_detergente_inicio())
		return;

	/* En END o luego de un error solo queda activo el servicio del buzzer. */
	if (!medsaf_fsm_enable && !medsaf_fsm_paused)
		return;

	/* Una pausa manual no debe reanudarse automaticamente por la puerta. */
	if (medsaf_fsm_paused && !medsaf_pausa_por_puerta &&
		!medsaf_reanudacion_manual_pendiente)
		return;

	/* Esperar que la traba quede mecanicamente accionada antes de leer el sensor. */
	if (medsaf_traba_puerta_tic)
		return;

	/* La puerta se controla antes de ejecutar cualquier estado del proceso. */
	if (!Medsaf_control_puerta())
		return;

	/* FULL es un nivel de seguridad y nunca un nivel normal de llenado. */
	if (!Medsaf_control_nivel_maximo())
		return;

	if (!Medsaf_control_nivel_invalido())
		return;

	if (medsaf_reanudacion_manual_pendiente && medsaf_fsm_paused)
	{
		Medsaf_fsm_continue();
		return;
	}

	if (!medsaf_fsm_enable || medsaf_fsm_paused)
		return;

	if ((medsaf_state == MEDSAF_INIT) && !medsaf_ticket_activo)
		Medsaf_ticket_iniciar();

	switch (medsaf_state)
	{
	case MEDSAF_INIT:
		MEDSAF_fsm_off_sistema();
		Medsaf_fsm_prepare_tank_init();
		Medsaf_cambiar_estado(MEDSAF_PREPARE_TANK);
		break;

	case MEDSAF_PREPARE_TANK:
		Medsaf_fsm_prepare_tank_runcycle();
		break;

	case MEDSAF_PRE_WASH:
		Medsaf_fsm_pre_wash_runcycle();
		break;

	case MEDSAF_WASH:
		Medsaf_fsm_wash_runcycle();
		break;

	case MEDSAF_RINSE:
		Medsaf_fsm_rinse_runcycle();
		break;

	case MEDSAF_FINAL_RINSE:
		Medsaf_fsm_final_rinse_runcycle();
		break;

	case MEDSAF_DISINFECTION:
		Medsaf_fsm_disinfection_runcycle();
		break;

	case MEDSAF_COOLING:
		Medsaf_fsm_cooling_runcycle();
		break;

	case MEDSAF_FINALIZAR_MANUAL:
		Medsaf_fsm_finish_runcycle();
		break;

	case MEDSAF_END:
		MEDSAF_fsm_off_sistema();
		Medsaf_puerta_desbloquear_si_segura();
		break;

	default:
		Medsaf_detener_por_error("Estado FSM invalido");
		break;
	}

	Medsaf_buzzer_controlar_transicion();
}

void Medsaf_puerta_servicio_termico(void)
{
	/* Fuera de un ciclo no se aplica la restriccion termica de la puerta. */
	if (!Medsaf_ciclo_activo())
	{
		MEDSAF_PUERTA_ON
		return;
	}

	/* Durante el ciclo, sus pausas y errores, bloquear por encima de 60 C. */
	if (!Medsaf_puerta_temperatura_segura())
	{
		MEDSAF_PUERTA_OFF
		return;
	}

	/* En reposo, al finalizar o durante una pausa manual se puede desbloquear. */
	if ((!medsaf_fsm_enable && !medsaf_fsm_paused &&
		 ((medsaf_state == MEDSAF_INIT) || (medsaf_state == MEDSAF_END))) ||
		(medsaf_fsm_paused && !medsaf_pausa_por_puerta &&
		 !medsaf_reanudacion_manual_pendiente))
	{
		MEDSAF_PUERTA_ON
	}
}
