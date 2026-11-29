#include <Arduino.h>

#include "LectorRFID.h"
#include "Led.h"
#include "Barrera.h"
#include "SensorUltrasonico.h"
#include "PantallaLCD.h"

// OBJETOS
LectorRFID rfid(10, 9);
Led rojo(6);
Led verde(5);
Barrera barrera(4, 0, 90);
SensorUltrasonico sensorEntrada(2, 3);
SensorUltrasonico sensorPaso(7, 8);
PantallaLCD pantalla(0x27, 16, 2);

// DISTANCIA MAXIMA PARA DETECTAR UN VEHICULO
const float DISTANCIA_MAX = 10.0;

//TIEMPO QUE MOSTRAMOS EL ERROR POR LCD
const unsigned long TIEMPO_ERROR=3000;
//INSTRANTE EN EL QUE OCURRIO EL ERROR
unsigned long tiempoError=0;

//MANEJO DEL BUZZER
bool buzzerSonando=false;
unsigned long tiempoBuzzer=0;
//------------------------------------------------
//MENSAJE DE PROCESSING
enum EstadoRespuesta{
    SIN_RESPUESTA,
    AUTORIZADO,
    ERROR_TARJETA,
    ERROR_CREDITOS,
    ERROR_COMPLETO,
    ERROR_ESTACIONADO,
    ERROR_NO_ESTACIONADO,
    AUTORIZAR_SALIDA
};
//ESTADO ACTUAL DE LA RESPUESTA 
EstadoRespuesta respuestaProcessing=SIN_RESPUESTA;
//GUARDAMOS EL UTLIMO ERROR
EstadoRespuesta ultimoError=SIN_RESPUESTA;

//DATOS DEL USUARIO AUTORIZADO
String nombreAutorizado="";
String CreditosRestantes="";
String plazaAsignada="";
//-------------------------------------------------

//ESTADOS DEL ESTACIONAMIENTO
enum EstadoSistema{
    ESPERANDO_VEHICULO,
    ESPERANDO_TARJETA,
    ESPERANDO_RESPUESTA,
    ESPERANDO_PASO,
    CERRANDO_BARRERA,
    MOSTRANDO_ERROR,
    ESPERANDO_ADMINISTRACION
};
//ESTADO INICIAL DEL SISTEMA
EstadoSistema estadoActual=ESPERANDO_VEHICULO;

//SENTIDO DE CIRCULACION
enum SentidoCirculacion{
  SIN_SENTIDO,
  INGRESO,
  SALIDA
};

//ESTADO DE CIRCULACION INICIAL
SentidoCirculacion sentidoActual=SIN_SENTIDO;


void recibirDatosProcessing();
void sonidoAutorizado();
void sonidoRechazado();

void setup(){
//INICIAMOS LA COMUNICACION SERIAL
Serial.begin(9600);

//INICIAMOS LOS COMPONENTES
rfid.iniciar();
rojo.iniciar();
verde.iniciar();
barrera.iniciar();
sensorEntrada.iniciar();
sensorPaso.iniciar();
pantalla.iniciar();

//BUZZER
pinMode(A0,OUTPUT);

//ESTADO DE LED
verde.apagar();
rojo.apagar();

pantalla.mostrarMensaje("Estacionamiento", "Bienvenidos");

}

//FUNCION LOOP
void loop(){

//DETECTAMOS LA PRESENCIA DE UN VEHIUCLO
if(estadoActual==ESPERANDO_VEHICULO){

  //GENERAMOS UNA MEDICION CON EL SENSOR DE ENTRADA
  sensorEntrada.generarMedicion();
  float distanciaEntrada=sensorEntrada.leerMedicion();//Guardamos el dato con la presicion del calculo Newton-Raphson


  //VERIFICAMOS SI HAY UN VEHICULO INGRESANDO
  if(distanciaEntrada>0 && distanciaEntrada<=DISTANCIA_MAX){
      
      //ACTUALIZAMOS ESTADO DEL SISTEMA
      sentidoActual=INGRESO;
      estadoActual=ESPERANDO_TARJETA;
      
      //MOSTRAMOS MENSAJE EN LCD
      pantalla.mostrarMensaje("Auto detectado", "Acerque tarjeta");
    }else{

      //MEDIMOS EL SENSOR DE SALIDA
      sensorPaso.generarMedicion();
      float distanciaPaso=sensorPaso.leerMedicion();

      //VERIFICAMOS SI HAY UN VEHICULO SALIENDO
      if(distanciaPaso>0 && distanciaPaso<=DISTANCIA_MAX){

        //ACTUALIZAMOS ESTADO DEL SISTEMA
        sentidoActual=SALIDA;
        estadoActual=ESPERANDO_TARJETA;

        pantalla.mostrarMensaje("Auto saliendo", "Acerque tarjeta");
      }
    }
}


//SI HAY VEHICULO, ESPERAMOS LA TARJETA RFID
if(estadoActual==ESPERANDO_TARJETA && rfid.hayTarjeta()){
    
    String uid=rfid.obtenerUID();

    pantalla.mostrarMensaje("Tarjeta leida", "Espere por favor...");
    
    //VERIFICAMOS EL SENTIDO DE INGRESO
    if(sentidoActual==INGRESO){

    Serial.print("UID_INGRESO:");
    Serial.println(uid);
}else{
  if(sentidoActual==SALIDA){

    Serial.print("UID_SALIDA:");
    Serial.println(uid);
  }
}

//MODIFICAMOS EL ESTADO ACTUAL DE ARDUINO
//ESPERAMOS LA RESPUESTA DE PROCESSING
estadoActual=ESPERANDO_RESPUESTA;
}


//RECIBIMOS LOS DATOS DE PROCESSING
  recibirDatosProcessing();


//INGRESO AUTORIZADO POR PROCESSING
if(estadoActual==ESPERANDO_RESPUESTA && sentidoActual==INGRESO && respuestaProcessing==AUTORIZADO){

//MOSTRAMOS LOS DATOS EN EL LCD
pantalla.mostrarMensaje(nombreAutorizado,"Cred:"+CreditosRestantes+" Plaza:"+plazaAsignada);

//CONTROLAMOS LOS LEDS
verde.encender();
rojo.apagar();

//ABRIMOS LA BARRERA
barrera.abrir();

sonidoAutorizado();//activamos el buzzer

//LIMPIAMOS LA RESPUESTA
respuestaProcessing=SIN_RESPUESTA;

//ESPERAMOS LA CONFIRMACION DEL SENSOR
estadoActual=ESPERANDO_PASO;
}


//SALIDA AUTORIZADA POR PROCESSING
if(estadoActual==ESPERANDO_RESPUESTA &&sentidoActual==SALIDA && respuestaProcessing==AUTORIZAR_SALIDA){

  //MOSTRAMOS MENSAJE EN EL LCD
  pantalla.mostrarMensaje("Salida permitida","Puede salir");

  //CONTROLAMOS LOS LED
  verde.encender();
  rojo.apagar();

  //ABRIMOS LA BARRERA
  barrera.abrir();

  //ACTIVAMOS EL BUZZER
  sonidoAutorizado();

  //LIMPIAMOS LA RESPUESTA
  respuestaProcessing=SIN_RESPUESTA;

  //ESPERAMOS LA CONFIRMACION DEL SENSOR
  estadoActual=ESPERANDO_PASO;
}

//-----------------------------------------------------------
//POSIBLES ERRORES CON EL USUARIO
//-----------------------------------------------------------
//TARJETA NO REGISTRADA
if(estadoActual==ESPERANDO_RESPUESTA && respuestaProcessing==ERROR_TARJETA){
  
  //MOSTRAMOS POR LCD
  pantalla.mostrarMensaje("ACCESO DENEGADO", "No registrado");

  rojo.encender();
  verde.apagar();
  sonidoRechazado();
  
  //INICIAMOS EL TEMPORIZADOR
  tiempoError=millis();
  
  //GUARDAMOS EL ULTIMO ERROR
  ultimoError=respuestaProcessing;
  //LIMPIAMOS RESPUESTA PROCESSING
  respuestaProcessing=SIN_RESPUESTA;
  
  //CAMBIAMOS EL ESTADO
  estadoActual=MOSTRANDO_ERROR;
}

//CREDITOS INSUFICIENTES
if(estadoActual==ESPERANDO_RESPUESTA && respuestaProcessing==ERROR_CREDITOS){
 
  pantalla.mostrarMensaje("ACCESO DENEGADO", "Sin credito");

  rojo.encender();
  verde.apagar();
  sonidoRechazado();
  
  //INICIAMOS EL TEMPORIZADOR
  tiempoError=millis();

  //GUARDAMOS EL ULTIMO ERROR
  ultimoError=respuestaProcessing;
  //LIMPIAMOS RESPUESTA PROCESSING
  respuestaProcessing=SIN_RESPUESTA;

  //CAMBIAMOS EL ESTADO
  estadoActual=MOSTRANDO_ERROR;
}

//ESTACIONAMIENTO COMPLETO
if(estadoActual==ESPERANDO_RESPUESTA && respuestaProcessing==ERROR_COMPLETO){

 pantalla.mostrarMensaje("ESTACIONAMIENTO", "COMPLETO");

 rojo.encender();
 verde.apagar();
 sonidoRechazado();

 tiempoError=millis();

 //GUARDAMOS EL ULTIMO ERROR
 ultimoError=respuestaProcessing;
 
 //LIMPIAMOS RESPUESTA PROCESSING
 respuestaProcessing=SIN_RESPUESTA;
 estadoActual=MOSTRANDO_ERROR;
}

//USUARIO YA ESTACIONADO(CUANDO EL USUARIO QUIERE INGRESAR)
if(estadoActual==ESPERANDO_RESPUESTA && respuestaProcessing==ERROR_ESTACIONADO){

  pantalla.mostrarMensaje("ACCESO DENEGADO","Ya estacionado");

  rojo.encender();
  verde.apagar();
  sonidoRechazado();

  tiempoError=millis();

  ultimoError=respuestaProcessing;
  //LIMPIAMOS RESPUESTA PROCESSING
  respuestaProcessing=SIN_RESPUESTA;

  //CAMBIAMOS EL ESTADO
  estadoActual=MOSTRANDO_ERROR;
}


//USUARIO NO ESTACIONADO(CUANDO EL USUARIO QUIERE SALIR)
if(estadoActual==ESPERANDO_RESPUESTA && respuestaProcessing==ERROR_NO_ESTACIONADO){

  pantalla.mostrarMensaje("SALIDA DENEGADA","No estacionado");

  rojo.encender();
  verde.apagar();
  sonidoRechazado();

  tiempoError=millis();

  ultimoError=respuestaProcessing;
  respuestaProcessing=SIN_RESPUESTA;

  estadoActual=MOSTRANDO_ERROR;
}
//------------------------------------------------------------------
//FINALIZAMOS LOS POSIBLES ERRORES DE USUARIOS
//------------------------------------------------------------------


//VERIFICAMOS SI TERMINO EL TIEMPO DE ERROR
if(estadoActual==MOSTRANDO_ERROR && millis()-tiempoError>=TIEMPO_ERROR){

  rojo.apagar();
  
  //TARJETA NO REGISTRADA
  if(ultimoError==ERROR_TARJETA){
   
   pantalla.mostrarMensaje("Espere por favor", "Registrando...");

   //ACTUALIZAMOS ESTADO DE SISTEMA
   estadoActual=ESPERANDO_ADMINISTRACION;
  }
  
  //CREDITOS INSUFICIENTES
  else if(ultimoError==ERROR_CREDITOS){

    pantalla.mostrarMensaje("Espere por favor", "Cargando creditos");

   //ACTUALIZAMOS ESTADO DE SISTEMA
   estadoActual=ESPERANDO_ADMINISTRACION;
   }


 //RESTO DE LOS ERRORES
else{

    pantalla.mostrarMensaje("Estacionamiento", "Bienvenidos");

    sentidoActual=SIN_SENTIDO;

    estadoActual=ESPERANDO_VEHICULO;
  }

  ultimoError=SIN_RESPUESTA;
}


//VERIFICAMOS SI PROCESSING RESPONDIO
//DESPUES DE UNA OPERACION ADMINISTRATIVA
if(estadoActual==ESPERANDO_ADMINISTRACION &&
   respuestaProcessing!=SIN_RESPUESTA){

  estadoActual=ESPERANDO_RESPUESTA;
}


//CONFIRMAMOS EL INGRESO DEL VEHICULO CON EL SENSOR PASO
if(estadoActual==ESPERANDO_PASO && sentidoActual==INGRESO){

sensorPaso.generarMedicion();

float distanciaPaso=sensorPaso.leerMedicion();///Guardamos el dato con la presicion del calculo Newton-Raphson

//EL VEHICULO COMIENZA A PASAR
if(distanciaPaso>0 && distanciaPaso<=DISTANCIA_MAX){//detecta el segundo sensor el vehiculo a esa distancia

//CONFIRMAMOS EL INGRESO A PROCESSING
Serial.println("INGRESO_CONFIRMADO");

//CAMBIAMOS EL ESTADO
estadoActual=CERRANDO_BARRERA;
}
}


//CONFIRMAMOS LA SALIDA DEL VEHICULO CON EL SENSOR ENTRADA
if(estadoActual==ESPERANDO_PASO && sentidoActual==SALIDA){
sensorEntrada.generarMedicion();

//Almacenamos valor 
float distanciaEntrada=sensorEntrada.leerMedicion();//Guardamos el dato con la presicion del calculo Newton-Raphson

if(distanciaEntrada>0 && distanciaEntrada<=DISTANCIA_MAX){

  //CONFIRMAMOS LA SALIDA A PROCESSING
  Serial.println("SALIDA_CONFIRMADA");

  //CAMBIAMOS EL ESTADO
  estadoActual=CERRANDO_BARRERA;
}
}

//CERRAMOS LA BARRERA DESPUES DEL INGRESO
if(estadoActual==CERRANDO_BARRERA && sentidoActual==INGRESO){

//COMPROBAMOS QUE EL AUTO SE ALEJO DEL SENSOR 
sensorPaso.generarMedicion();

float distanciaPaso=sensorPaso.leerMedicion();

 if(distanciaPaso>DISTANCIA_MAX){

  barrera.cerrar();
  verde.apagar();

  //MOSTRAMOS EL MENSAJE DE BIENVENIDA
  pantalla.mostrarMensaje("Estacionamiento", "Bienvenidos");

  //CAMBIAMOS EL SENTIDO DE CIRCULACION
  sentidoActual=SIN_SENTIDO;

  //CAMBIAMOS EL ESTADO
  estadoActual=ESPERANDO_VEHICULO;
 }
}


//CERRAMOS LA BARRERA DESPUES DE LA SALIDA
if(estadoActual==CERRANDO_BARRERA && sentidoActual==SALIDA){

//COMPROBAMOS QUE EL AUTO SE ALEJO DEL SENSOR PASO
sensorEntrada.generarMedicion();

  float distanciaEntrada=sensorEntrada.leerMedicion();

  if(distanciaEntrada>DISTANCIA_MAX){

    barrera.cerrar();

    verde.apagar();

    pantalla.mostrarMensaje("Estacionamiento","Bienvenidos");

    sentidoActual=SIN_SENTIDO;

    estadoActual=ESPERANDO_VEHICULO;
  }
}

//MANEJO DEL TIEMPO DEL BUZZER
if(buzzerSonando && millis()-tiempoBuzzer>=300){

  noTone(A0);
  buzzerSonando=false;
}
  delay(200);
}
//TERMINA LA FUNCION LOOP




void recibirDatosProcessing(){
//INICIAMOS LA COMUNICACION CON EL PUERTO SERIE
if(Serial.available()>0){

  String mensaje=Serial.readStringUntil('\n');//Recibimos la info que nos llega por puerto serial y la almacenamos

  mensaje.trim();
 
  //SI EL ESTADO ACTUAL DE ARDUINO, ES DIFERENTE A LOS 3 ESTADOS, SALIMOS DE LA FUNCION.
  if(estadoActual!=ESPERANDO_RESPUESTA && estadoActual!=ESPERANDO_ADMINISTRACION && estadoActual!=MOSTRANDO_ERROR){

  return;
}


  //INGRESO AUTORIZADO
  if(mensaje.startsWith("AUTORIZADO:")){

    int separador1=mensaje.indexOf(':',11);//buscamos el segundo separador despues del separador autorizado(depende el nombre de usuario)
    int separador2=mensaje.indexOf(':',separador1+1);//buscamos el tercer separador(":")

    //VERIFICAMOS QUE EXISTAN LOS SEPARADORES
    if(separador1!=-1 && separador2!=-1){

    //EXTRAEMOS EL NOMBRE DE USUARIO
    nombreAutorizado=mensaje.substring(11,separador1);

    //EXTRAEMOS LOS CREDITOS RESTANTES 
    CreditosRestantes=mensaje.substring(separador1+1,separador2);
    
    //EXTRAEMOS LA PLAZA ASIGNADA
    plazaAsignada=mensaje.substring(separador2+1);
    //ACTUALIZAMOS RESPUESTA
    respuestaProcessing=AUTORIZADO;

    }
  }

 //SALIDA AUTORIZADA
 else if(mensaje=="AUTORIZAR_SALIDA"){
  respuestaProcessing=AUTORIZAR_SALIDA;
}

 //TARJETA NO REGISTRADA
 else if(mensaje=="ERROR:TARJETA"){
  respuestaProcessing=ERROR_TARJETA;
}

 //CREDITOS INSUFICIENTES
 else if(mensaje=="ERROR:CREDITOS"){
  respuestaProcessing=ERROR_CREDITOS;
}

 //ESTACIONAMIENTO COMPLETO
 else if(mensaje=="ERROR:COMPLETO"){
  respuestaProcessing=ERROR_COMPLETO;
}

 //USUARIO YA ESTACIONADO
 else if(mensaje=="ERROR:ESTACIONADO"){
  respuestaProcessing=ERROR_ESTACIONADO;
}

 //USUARIO NO ESTACIONADO
 else if(mensaje=="ERROR:NO_ESTACIONADO"){
  respuestaProcessing=ERROR_NO_ESTACIONADO;
}
}
}
 

 

//FUNCIONES PARA EL MANEJO DEL BUZZER
void sonidoAutorizado(){
  tone(A0,1500);
  tiempoBuzzer=millis();
  buzzerSonando=true;
}

void sonidoRechazado(){
  tone(A0,400);
  tiempoBuzzer=millis();
  buzzerSonando=true;
}
