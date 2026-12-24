#include "plugin.h"
#include "common.h"
#include "CCamera.h"
#include "CVehicle.h"
#include "CWorld.h"
#include "eCamMode.h"

using namespace plugin;

class IVCam {
public:
    IVCam() {
        Events::gameProcessEvent += []() {
            CVehicle* pPlayerVeh = FindPlayerVehicle(-1, false);
            if (pPlayerVeh) {
                if (pPlayerVeh->m_nVehicleSubClass == VEHICLE_AUTOMOBILE) {
                    if (TheCamera.m_aCams[TheCamera.m_nActiveCam].m_nMode == MODE_1STPERSON)
                        return;

                    CMatrix& camMatrix = TheCamera.m_mCameraMatrix;
                    CVector rightVector = camMatrix.GetRight();

                    float shiftAmount = 0.45f;
                    float safety = 0.30f;

                    CVector baseCamPos = camMatrix.GetPosition();
                    CVector testEndPos = baseCamPos + (rightVector * (shiftAmount + safety));

                    CColPoint colPoint;
                    CEntity* hitEntity = nullptr;

                    bool bHitWall = CWorld::ProcessLineOfSight(
                        baseCamPos,     // start point
                        testEndPos,     // end point
                        colPoint,       // output collision info
                        hitEntity,      // output hit entity
                        true,           // check buildings
                        false,          // check vehicles
                        false,          // check peds
                        false,          // check objects
                        false,          // check dummies
                        true,           // see through stuff
                        false,          // ignore camera target spheres
                        false           // shoot through stuff
                    );

                    float finalShift = shiftAmount;

                    if (bHitWall) {
                        CVector separatingVec = colPoint.m_vecPoint - baseCamPos;
                        float distToWall = separatingVec.Magnitude();

                        if (distToWall > safety) {
                            finalShift = distToWall - safety;
                            if (finalShift > shiftAmount) {
                                finalShift = shiftAmount;
                            }
                        }
                        else {
                            finalShift = 0.0f;
                        }
                    }

                    camMatrix.GetPosition() = baseCamPos + (rightVector * finalShift);
                    TheCamera.CopyCameraMatrixToRWCam(true);
                }
            }
            };
    }
} ivcamera;