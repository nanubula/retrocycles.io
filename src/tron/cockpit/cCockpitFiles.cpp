/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2005  by
and the AA DevTeam (see the file AUTHORS(.txt) in the main source directory)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

***************************************************************************

*/

// The cockpit files that come with the game, as 0.4 has them: Anonymous/standard-0.0.1 (0.4's default, from
// resource.armagetronad.net) and AATeam/classic (resource/proto).

#include "cockpit/cCockpitFiles.h"

#include <locale>
#include <sstream>

namespace {

// cockpit.dtd of 0.4 (resource/proto) with resource.dtd and its parameter entities written out, so it can stand inside a document
char const sc_dtd[] = R"aacockpit(<!-- version="0.3.1-c" -->

<!ELEMENT Resource (Cockpit)>
<!ATTLIST Resource
	type CDATA "aacockpit"
	name CDATA #REQUIRED
	author CDATA 'Anonymous'
	version CDATA #REQUIRED
	category CDATA 'unsorted'
	commissioner CDATA #IMPLIED
>



<!ELEMENT Cockpit ((BarGauge | NeedleGauge | Map | Label | VerticalBarGauge | Rectangle | WidgetTemplate | Camview )+)>
<!ATTLIST Cockpit version CDATA #REQUIRED>

<!ELEMENT WidgetTemplate ((DataSet |
                  Position |
                  Size |
                  ShowCurrent |
                  ShowMaximum |
                  ShowMinimum |
                  Reverse |
                  Angles |
                  Caption |
                  Background |
                  Foreground |
                  LineColor |
                  MapModes
                  )*)>
<!ATTLIST WidgetTemplate camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>
<!ATTLIST WidgetTemplate id CDATA #REQUIRED>

<!ELEMENT BarGauge ((DataSet |
                  Position |
                  Size |
                  ShowCurrent |
                  ShowMaximum |
                  ShowMinimum |
                  Reverse |
                  Caption |
                  Background |
                  Foreground |
                  LineColor
                  )*)>
<!ATTLIST BarGauge camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT VerticalBarGauge ((DataSet |
                  Position |
                  Size |
                  ShowCurrent |
                  ShowMaximum |
                  ShowMinimum |
                  Reverse |
                  Caption |
                  Background |
                  Foreground |
                  LineColor
                  )*)>
<!ATTLIST VerticalBarGauge camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT Rectangle ((DataSet |
                  Position |
                  Size |
                  Background |
                  Foreground
                  )*)>
<!ATTLIST Rectangle camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT NeedleGauge ((DataSet |
                  Position |
                  Size |
                  ShowCurrent |
                  ShowMaximum |
                  ShowMinimum |
                  Reverse |
                  Angles |
                  Caption |
                  Background |
                  Foreground
                  )*)>
<!ATTLIST NeedleGauge camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT Label ((DataSet |
                  Position |
                  Size |
                  Caption |
                  Face
                  )*)>
<!ATTLIST Label camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT Map ((   Position |
                   Size |
                   Background |
                   MapModes
                  )*)>
<!ATTLIST Map camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>

<!ELEMENT Camview (( Position |
                   	 Size |
                   	 Background |
                   	 Translation |
                   	 Rotation |
                   	 FOV |
                   	 Mirror |
                   	 Rise |
                   	 MainCameraDir
                  )*)>
<!ATTLIST Camview camera CDATA '*'
    viewport (all | top | cycle) 'all'
    toggle CDATA '0'
    toggleSticky (true | false) 'true'
    toggleDefault (on | off) 'on'
    usetemplate CDATA ''
    part CDATA ''>
<!ATTLIST Camview view CDATA #REQUIRED>

<!ELEMENT Translation EMPTY>
<!ATTLIST Translation x CDATA "0">
<!ATTLIST Translation y CDATA "0">
<!ATTLIST Translation z CDATA "0">

<!ELEMENT Rotation EMPTY>
<!ATTLIST Rotation value CDATA "0">

<!ELEMENT FOV EMPTY>
<!ATTLIST FOV value CDATA "0">

<!ELEMENT Mirror EMPTY>
<!ATTLIST Mirror value (true | false) "false">

<!ELEMENT Rise EMPTY>
<!ATTLIST Rise value CDATA "0">

<!ELEMENT MainCameraDir EMPTY>
<!ATTLIST MainCameraDir value (true | false) "false">

<!ELEMENT DataSet ((AtomicData | Conditional | Math | Value)+)>
<!ATTLIST DataSet id CDATA "">

<!ELEMENT AtomicData EMPTY>
<!ATTLIST AtomicData field (source | minimum | maximum) "source">
<!ATTLIST AtomicData source CDATA #REQUIRED>
<!ATTLIST AtomicData precision CDATA "1">
<!ATTLIST AtomicData minwidth CDATA "0">
<!ATTLIST AtomicData fill CDATA "0">

<!ELEMENT Conditional (IfTrue, IfFalse)>
<!ATTLIST Conditional field (source | minimum | maximum) "source">
<!ATTLIST Conditional lvalue CDATA #REQUIRED>
<!ATTLIST Conditional rvalue CDATA #REQUIRED>
<!ATTLIST Conditional operator (lt | gt | eq | ne | le | ge) #REQUIRED>

<!ELEMENT IfTrue ((AtomicData | Conditional | Math | Value))>
<!ELEMENT IfFalse ((AtomicData | Conditional | Math | Value))>
<!ELEMENT LValue ((AtomicData | Conditional | Math | Value))>
<!ELEMENT RValue ((AtomicData | Conditional | Math | Value))>

<!ELEMENT Math (LValue?, RValue?)>
<!ATTLIST Math field (source | minimum | maximum) "source">
<!ATTLIST Math lvalue CDATA "0.">
<!ATTLIST Math rvalue CDATA "0.">
<!ATTLIST Math type (sum | difference | product | quotient | root | power) #REQUIRED>
<!ATTLIST Math precision CDATA "1">
<!ATTLIST Math minwidth CDATA "0">
<!ATTLIST Math fill CDATA "0">

<!ELEMENT Value EMPTY>
<!ATTLIST Value expr CDATA #REQUIRED>
<!ATTLIST Value field (source | minimum | maximum) "source">

<!ELEMENT Position EMPTY>
<!ATTLIST Position x CDATA #REQUIRED>
<!ATTLIST Position y CDATA #REQUIRED>
<!-- z axis not currently implemented for gauges, and not required for any gauges -->
<!ATTLIST Position z CDATA #IMPLIED>

<!ELEMENT Size EMPTY>
<!ATTLIST Size height CDATA #REQUIRED>
<!ATTLIST Size width CDATA #REQUIRED>

<!ELEMENT ShowMinimum EMPTY>
<!ATTLIST ShowMinimum value (true | false) "true">

<!ELEMENT ShowMaximum EMPTY>
<!ATTLIST ShowMaximum value (true | false) "true">

<!ELEMENT ShowCurrent EMPTY>
<!ATTLIST ShowCurrent value (true | false) "true">

<!ELEMENT Reverse EMPTY>
<!ATTLIST Reverse value (true | false) "true">

<!ELEMENT Angles EMPTY>
<!ATTLIST Angles min CDATA "0">
<!ATTLIST Angles max CDATA "180">

<!ELEMENT Caption (Text?) >
<!ATTLIST Caption location (top | bottom | off) "bottom">

<!ELEMENT Text EMPTY>
<!ATTLIST Text value CDATA #REQUIRED>

<!ELEMENT Background (Image?,Solid?,Gradient?)>
<!ELEMENT Foreground (Image?,Solid?,Gradient?)>
<!ELEMENT LineColor (Image?,Solid?,Gradient?)>

<!-- Graphic is a regular graphic file, like something.png.  ResourceGraphic is a resource xml
file that contains more information on the image and may be a case of YouMightNeedThis -->
<!ELEMENT Image (Graphic?,ResourceGraphic?)>
<!ATTLIST Image
    scale_x CDATA '1'
    scale_y CDATA '1'
    repeat (none | x | y | both) 'both'
>

<!ELEMENT Graphic EMPTY>
<!ATTLIST Graphic
    name CDATA #REQUIRED
    author CDATA #IMPLIED
    version CDATA #REQUIRED
    category CDATA #IMPLIED
    extension CDATA 'png'
    uri CDATA ""
>

<!ELEMENT Solid (Color?)>
<!ELEMENT Gradient (Color+)>
<!ATTLIST Gradient orientation (horizontal | vertical | value) "value">

<!ELEMENT ResourceGraphic (Location?)>

<!ELEMENT Color EMPTY>
<!ATTLIST Color r CDATA #REQUIRED>
<!ATTLIST Color g CDATA #REQUIRED>
<!ATTLIST Color b CDATA #REQUIRED>
<!ATTLIST Color alpha CDATA #REQUIRED>
<!ATTLIST Color at CDATA "0">

<!ELEMENT Face (Table?)>

<!ELEMENT Table (Row+)>

<!ELEMENT Row (Cell+)>

<!ELEMENT Cell (Text|GameData)*>

<!ELEMENT MapModes (MapMode+)>
<!ATTLIST MapModes toggleKey CDATA "0">
<!ELEMENT MapMode EMPTY>
<!ATTLIST MapMode mode (full | closestZone | cycle) "full"
                  rotation (fixed | spawn | cycle | camera) "spawn"
                  zoomFactor CDATA "3"
                  clipMode (rectangle | ellipse) "rectangle">

<!-- GameData provides a textual display of game data -->
<!ELEMENT GameData EMPTY>
<!-- data is the attribute that references a previous Data by id -->
<!ATTLIST GameData data CDATA #REQUIRED>


)aacockpit";

// Anonymous/standard-0.0.1.aacockpit.xml
char const sc_file0[] = R"aacockpit(<?xml version="1.0" encoding="ISO-8859-1" standalone="no"?>
<!DOCTYPE Resource SYSTEM "AATeam/cockpit-0.3.0.dtd">

<Resource type="aacockpit" name="standard" version="0.0.1" author="Anonymous" category="">
    <Cockpit version="0.0.1">
        <!-- Example configuration for an old speed meter -->
        <NeedleGauge part="speed" camera="^in">
            <DataSet>
                <AtomicData field="source" source="player_speed" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="max_speed" />
            </DataSet>
            <Position x="-0.165" y="-0.9" />
            <Size height="0.15" width="0.15" />
            <ShowCurrent value="true" />
            <ShowMaximum value="true" />
            <ShowMinimum value="true" />
            <Caption location="bottom">
                <Text value="Speed" />
            </Caption>
            <Foreground>
                <Solid>
                    <Color r="1." g="0." b="0." alpha="1." />
                </Solid>
            </Foreground>
        </NeedleGauge>

        <!-- Example configuration for a new rubber meter -->
        <BarGauge part="rubber" camera="^in">
            <DataSet>
                <AtomicData field="source" source="player_rubber" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="cycle_rubber" />
            </DataSet>
            <Position x="-0.55" y="-0.9" />
            <Size height="0.05" width="0.15" />
            <ShowCurrent value="true" />
            <ShowMaximum value="true" />
            <ShowMinimum value="true" />
            <Caption location="bottom">
                <Text value="Rubber" />
            </Caption>
            <Background>
                <Solid>
                    <Color r="1." g="1." b="1." alpha=".5" />
                </Solid>
            </Background>
            <Foreground>
                <Gradient orientation="value">
                    <Color r="0." g="1." b="0." alpha=".9" at="0." />
                    <Color r="0." g="1." b="0." alpha=".9" at=".3" />
                    <Color r="1." g="1." b="0." alpha=".9" at=".6" />
                    <Color r="1." g="0." b="0." alpha=".9" at=".8" />
                    <Color r="1." g="0." b="0." alpha=".9" at="1." />
                </Gradient>
            </Foreground>
            <LineColor>
                <Solid>
                    <Color r="0" g="0" b="0" alpha="0" />
                </Solid>
            </LineColor>
        </BarGauge>
        <BarGauge part="brakes" camera="^in">
            <DataSet>
                <AtomicData field="source" source="player_brakes" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="1" />
            </DataSet>
            <Position x="0.25" y="-0.9" />
            <Size height="0.05" width="0.15" />
            <ShowCurrent value="true" />
            <ShowMaximum value="true" />
            <ShowMinimum value="true" />
            <Caption location="bottom">
                <Text value="Brakes" />
            </Caption>
            <Background>
                <Solid>
                    <Color r="1." g="1." b="1." alpha=".5" />
                </Solid>
            </Background>
            <Foreground>
                <Gradient orientation="value">
                    <Color r="1." g="0." b="0." alpha=".9" at="0." />
                    <Color r="1." g="1." b="0." alpha=".9" at=".5" />
                    <Color r="0." g="1." b="0." alpha=".9" at="1." />
                </Gradient>
            </Foreground>
            <LineColor>
                <Solid>
                    <Color r="0" g="0" b="0" alpha="0" />
                </Solid>
            </LineColor>
        </BarGauge>

        <!-- Example configuration for a Enemies: x Mates: y display -->
        <Label part="alive" camera="^in">
            <DataSet id="enemies">
                <AtomicData field="source" source="enemies_alive" />
            </DataSet>
            <DataSet id="friends">
                <AtomicData field="source" source="friends_alive" />
            </DataSet>
            <Position x="0.06" y="-0.96" />
            <Size height="0.035" width="0.017" /> <!-- Size would be the font size in this case -->
            <Caption location="off">
                <Text value="Player Status" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Enemies:" /></Cell>
                        <Cell><GameData data="enemies" /></Cell>
                        <Cell><Text value="Friends:" /></Cell>
                        <Cell><GameData data="friends" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <Label part="ping" camera="^in">
            <DataSet id="ping">
                <AtomicData field="source" source="current_ping" />
            </DataSet>
            <Position x="-0.15" y="-0.96" />
            <Size height="0.035" width="0.017" /> <!-- Size would be the font size in this case -->
            <Caption location="off">
                <Text value="Player Status" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Ping:" /></Cell>
                        <Cell><GameData data="ping" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <Label part="fastest" camera="^in">
            <DataSet id="number">
                <AtomicData source="fastest_speed_round" />
            </DataSet>
            <DataSet id="name">
                <AtomicData source="fastest_name_round" />
            </DataSet>
            <Position x="-0.7" y="-0.96" />
            <Size height="0.035" width="0.017" /> <!-- Size would be the font size in this case -->
            <Caption location="off">
                <Text value="Fastest" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Fastest:" /></Cell>
                        <Cell><GameData data="name" /></Cell>
                        <Cell><Text value="(" /><GameData data="number" /><Text value=")" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <Label part="score" camera="^in">
            <DataSet id="myscore">
                <AtomicData source="current_score" />
            </DataSet>
            <DataSet id="topscore">
                <AtomicData source="top_score" />
            </DataSet>
            <DataSet id="color">
                <Conditional field="source" lvalue="current_score" rvalue="top_score" operator="eq">
                    <IfTrue>
                        <AtomicData source="0xff9d50" />
                    </IfTrue>
                    <IfFalse>
                        <Conditional lvalue="current_score" rvalue="top_score" operator="gt">
                            <IfTrue>
                                <AtomicData source="0x11ff11" />
                            </IfTrue>
                            <IfFalse>
                                <AtomicData source="0x11ffff" />
                            </IfFalse>
                        </Conditional>
                    </IfFalse>
                </Conditional>
            </DataSet>
            <Position x="-.93" y="-.88" />
            <Size height="0.04" width="0.02" /> <!-- Size would be the font size in this case -->
            <Caption location="top">
                <Text value="Scores" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><GameData data="color" /><Text value="Me:" /></Cell>
                        <Cell><GameData data="color" /><Text value="Top:" /></Cell>
                    </Row>
                    <Row>
                        <Cell><GameData data="color" /><GameData data="myscore" /></Cell>
                        <Cell><GameData data="color" /><GameData data="topscore" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <Label part="clock" camera="^in" viewport="top">
            <DataSet id="hours">
                <AtomicData source="current_hours12h" minwidth="2" fill="0" />
            </DataSet>
            <DataSet id="minutes">
                <AtomicData source="current_minutes" minwidth="2" fill="0" />
            </DataSet>
            <DataSet id="ampm">
                <Conditional field="source" lvalue="current_hours" rvalue="12" operator="lt">
                    <IfTrue>
                        <AtomicData source="AM" />
                    </IfTrue>
                    <IfFalse>
                        <AtomicData source="PM" />
                    </IfFalse>
                </Conditional>
            </DataSet>
            <DataSet id="fps">
                <AtomicData source="current_framerate" />
            </DataSet>
            <Position x="0.4" y="0.45" />
            <Size height="0.04" width="0.02" />
            <Caption location="off">
                <Text value="Time/Fps" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><GameData data="hours" /><Text value=":" /><GameData data="minutes" /><Text value=" " /><GameData data="ampm" /></Cell>
                    </Row>
                    <Row>
                        <Cell><GameData data="fps" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <BarGauge part="fpsbar" camera="^in">
            <DataSet>
                <AtomicData field="source" source="current_framerate" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="100" />
            </DataSet>
            <Position x=".89" y=".38" />
            <Size height="0.03" width="0.08" />
            <ShowCurrent value="false" />
            <ShowMaximum value="false" />
            <ShowMinimum value="false" />
            <Background>
                <Solid>
                    <Color r="1." g="0." b="0." alpha="1." />
                </Solid>
            </Background>
            <Foreground>
                <Solid>
                    <Color r="0." g="1." b="0." alpha="1." />
                </Solid>
            </Foreground>
            <LineColor>
                <Solid>
                    <Color r="0" g="0" b="0" alpha="0" />
                </Solid>
            </LineColor>
        </BarGauge>
        <Map part="map" camera="^in">
            <Position x="0.73" y="-0.72" />
            <Size height="0.25" width="0.25" />
        </Map>
<!-- Lucifer's incam cockpit follows -->
        <BarGauge part="speed" camera="in">
            <DataSet>
                <AtomicData field="source" source="player_speed" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="80" />
            </DataSet>
            <Position x="0.4" y="-0.4" />
            <Size height="0.015" width="0.15" />
            <ShowCurrent value="false" />
            <ShowMaximum value="false" />
            <ShowMinimum value="false" />
            <Caption location="top">
                <Text value="Speed" />
            </Caption>
            <Background>
                <Solid>
                    <Color r="0.1" g="0.3" b="0.2" alpha="0.2" />
                </Solid>
            </Background>
            <Foreground>
                <Solid>
                    <Color r="1." g="0." b="0." alpha="1." />
                </Solid>
            </Foreground>
        </BarGauge>
        <!-- Brakes -->
        <BarGauge part="brakes" camera="in">
            <DataSet>
                <AtomicData field="source" source="player_brakes" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="1" />
            </DataSet>
            <Position x="-0.4" y="-0.4" />
            <Size height="0.015" width="0.15" />
            <ShowCurrent value="false" />
            <ShowMaximum value="false" />
            <ShowMinimum value="false" />
            <Caption location="top">
                <Text value="Brakes" />
            </Caption>
            <Background>
                <Solid>
                    <Color r="0.1" g="0.3" b="0.2" alpha="0.2" />
                </Solid>
            </Background>
            <Foreground>
                <Gradient orientation="horizontal">
                    <Color r="0.0" g="0.0" b="1.0" alpha="0.7" at="0.0" />
                    <Color r="1.0" g="0.0" b="0.0" alpha="0.7" at="1.0" />
                </Gradient>
            </Foreground>
        </BarGauge>
        <BarGauge part="rubber" camera="in">
            <DataSet>
                <AtomicData field="source" source="player_rubber" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="1" />
            </DataSet>
            <Position x="-0.4" y="-0.6" />
            <Size height="0.015" width="0.15" />
            <ShowCurrent value="false" />
            <ShowMaximum value="false" />
            <ShowMinimum value="false" />
            <Caption location="bottom">
                <Text value="Rubber" />
            </Caption>
            <Background>
                <Solid>
                    <Color r="0.1" g="0.3" b="0.2" alpha="0.2" />
                </Solid>
            </Background>
            <Foreground>
                <Gradient orientation="horizontal">
                    <Color r="0.0" g="0.0" b="1.0" alpha="0.7" at="0.0" />
                    <Color r="1.0" g="0.0" b="0.0" alpha="0.7" at="1.0" />
                </Gradient>
            </Foreground>
        </BarGauge>

        <!-- Enemies alive -->
        <Label part="alive" camera="in">
            <DataSet id="enemies">
                <AtomicData field="source" source="enemies_alive" />
            </DataSet>
            <DataSet id="friends">
                <AtomicData field="source" source="friends_alive" />
            </DataSet>
            <DataSet id="enemiescolor">
                <Conditional field="source" lvalue="enemies_alive" rvalue="friends_alive" operator="eq">
                    <IfTrue>
                        <AtomicData source="0x0000ff" />
                    </IfTrue>
                    <IfFalse>
                        <Conditional lvalue="enemies_alive" rvalue="friends_alive" operator="gt">
                            <IfTrue>
                                <AtomicData source="0x00ff66" />
                            </IfTrue>
                            <IfFalse>
                                <AtomicData source="0xff0000" />
                            </IfFalse>
                        </Conditional>
                    </IfFalse>
                </Conditional>
            </DataSet>
            <DataSet id="friendscolor">
                <Conditional field="source" lvalue="enemies_alive" rvalue="friends_alive" operator="eq">
                    <IfTrue>
                        <AtomicData source="0x0000ff" />
                    </IfTrue>
                    <IfFalse>
                        <Conditional lvalue="enemies_alive" rvalue="friends_alive" operator="gt">
                            <IfTrue>
                                <AtomicData source="0xff0000" />
                            </IfTrue>
                            <IfFalse>
                                <AtomicData source="0x00ff66" />
                            </IfFalse>
                        </Conditional>
                    </IfFalse>
                </Conditional>
            </DataSet>
            <Position x="-0.475" y="-0.4" />
            <Size height="0.06" width="0.017" /> <!-- Size would be the font size in this case -->
            <Caption location="off">
                <Text value="Player Status" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><GameData data="enemiescolor" /><Text value="Enemies:" /></Cell>
                        <Cell><GameData data="enemiescolor" /><GameData data="enemies" /></Cell>
                    </Row>
                    <Row>
                        <Cell><GameData data="friendscolor" /><Text value="Friends:" /></Cell>
                        <Cell><GameData data="friendscolor" /><GameData data="friends" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
        <!-- FPS -->
        <BarGauge part="fpsbar" camera="in">
            <DataSet>
                <AtomicData field="source" source="current_framerate" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="100" />
            </DataSet>
            <Position x="0" y="0.45" />
            <Size height="0.03" width="0.08" />
            <ShowCurrent value="true" />
            <ShowMaximum value="true" />
            <ShowMinimum value="true" />
            <Background>
                <Solid>
                    <Color r="0." g="1." b="0." alpha="1." />
                </Solid>
            </Background>
            <Foreground>
                <Solid>
                    <Color r="1." g="0." b="0." alpha="1." />
                </Solid>
            </Foreground>
        </BarGauge>

        <!-- HUD Map (obviously) -->
        <Map part="map" camera="in">
            <Position x="0" y="-0.759" />
            <Size height="0.24" width="0.24" />
        </Map>
    </Cockpit>
</Resource>
)aacockpit";

// AATeam/classic.aacockpit.xml
char const sc_file1[] = R"aacockpit(<?xml version="1.0" encoding="ISO-8859-1" standalone="no"?>
<!DOCTYPE Resource SYSTEM "cockpit.dtd">

<Resource type="aacockpit" name="classic" version="0.0.1" author="wrtlprnft" category="">
    <Cockpit version="0.0.1">
	<!-- Template for all needle gauges -->
	<WidgetTemplate id="ng">
            <Position x="0." y="-0.9" />
            <Size height="0.175" width="0.175" />
            <ShowCurrent value="true" />
            <ShowMaximum value="true" />
            <ShowMinimum value="true" />
            <Foreground>
                <Solid>
                    <Color r="1." g="1." b="1." alpha="1." />
                </Solid>
            </Foreground>
	</WidgetTemplate>
	<!-- Template for text displays -->
	<WidgetTemplate id="text">
            <Size height="0.039" width="0.0195" />
	</WidgetTemplate>

        <!-- speed meter -->
        <NeedleGauge part="speed" usetemplate="ng">
            <DataSet>
                <AtomicData field="source" source="player_speed" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="max_speed" />
            </DataSet>
            <Caption location="bottom">
                <Text value="0xff3333Speed" />
            </Caption>
        </NeedleGauge>

        <!-- rubber meter -->
        <NeedleGauge part="rubber" usetemplate="ng">
            <DataSet>
                <AtomicData field="source" source="player_rubber" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="cycle_rubber" />
            </DataSet>
            <Position x="-0.48" y="0." />
            <Caption location="bottom">
                <Text value="0xff3333Rubber" />
            </Caption>
        </NeedleGauge>

	<!-- brake meter -->
        <NeedleGauge part="brakes" usetemplate="ng">
            <DataSet>
                <AtomicData field="source" source="player_brakes" />
                <AtomicData field="minimum" source="0" />
                <AtomicData field="maximum" source="1" />
            </DataSet>
            <Position x="0.48" y="0." />
            <Caption location="bottom">
                <Text value="0xff3333Brakes" />
            </Caption>
        </NeedleGauge>

        <!-- Enemies: x Mates: y display -->
        <Label part="alive" usetemplate="text">
            <DataSet id="enemies">
                <AtomicData field="source" source="enemies_alive" />
            </DataSet>
            <DataSet id="friends">
                <AtomicData field="source" source="friends_alive" />
            </DataSet>
            <Position x="0.35" y="-0.95" />
            <Caption location="off">
                <Text value="Player Status" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Enemies:" /></Cell>
                        <Cell><GameData data="enemies" /></Cell>
                        <Cell><Text value="Friends:" /></Cell>
                        <Cell><GameData data="friends" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>

	<!-- ping -->
        <Label part="ping" usetemplate="text">
            <DataSet id="ping">
                <AtomicData field="source" source="current_ping" />
            </DataSet>
            <Position x=".75" y="-0.95" />
            <Caption location="off">
                <Text value="Player Status" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Ping:" /></Cell>
                        <Cell><GameData data="ping" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>

	<!-- fastest -->
        <Label part="fastest" usetemplate="text">
            <DataSet id="number">
                <AtomicData source="fastest_speed_round" />
            </DataSet>
            <DataSet id="name">
                <AtomicData source="fastest_name_round" />
            </DataSet>
            <Position x="-0.175" y="-0.95" />
	    <Size height="0.9230769230769230769" width="0.9230769230769230769" />
            <Caption location="off">
                <Text value="Fastest" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><Text value="Fastest:" /></Cell>
                        <Cell><GameData data="name" /></Cell>
                        <Cell><Text value="(" /><GameData data="number" /><Text value=")" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>

	<!-- scores -->
        <Label part="score" usetemplate="text">
            <DataSet id="myscore">
                <AtomicData source="current_score" />
            </DataSet>
            <DataSet id="topscore">
                <AtomicData source="top_score" />
            </DataSet>
            <DataSet id="color">
                <Conditional field="source" lvalue="current_score" rvalue="top_score" operator="eq">
                    <IfTrue>
                        <AtomicData source="0xff9d50" />
                    </IfTrue>
                    <IfFalse>
                        <Conditional lvalue="current_score" rvalue="top_score" operator="gt">
                            <IfTrue>
                                <AtomicData source="0x11ff11" />
                            </IfTrue>
                            <IfFalse>
                                <AtomicData source="0x11ffff" />
                            </IfFalse>
                        </Conditional>
                    </IfFalse>
                </Conditional>
            </DataSet>
            <Position x="-.93" y="-.88" />
            <Caption location="top">
                <Text value="Scores" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><GameData data="color" /><Text value="Me:" /></Cell>
                        <Cell><GameData data="color" /><Text value="Top:" /></Cell>
                    </Row>
                    <Row>
                        <Cell><GameData data="color" /><GameData data="myscore" /></Cell>
                        <Cell><GameData data="color" /><GameData data="topscore" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>

	<!-- combined meter for rest -->
        <Label part="clock" usetemplate="text" viewport="top">
            <DataSet id="hours">
                <AtomicData source="current_hours12h" minwidth="2" fill="0" />
            </DataSet>
            <DataSet id="minutes">
                <AtomicData source="current_minutes" minwidth="2" fill="0" />
            </DataSet>
            <DataSet id="ampm">
                <Conditional field="source" lvalue="current_hours" rvalue="12" operator="lt">
                    <IfTrue>
                        <AtomicData source="AM" />
                    </IfTrue>
                    <IfFalse>
                        <AtomicData source="PM" />
                    </IfFalse>
                </Conditional>
            </DataSet>
            <DataSet id="fps">
                <AtomicData source="current_framerate" />
            </DataSet>
            <Position x="0.4" y="0.45" />
            <Caption location="off">
                <Text value="Time/Fps" />
            </Caption>
            <Face>
                <Table>
                    <Row>
                        <Cell><GameData data="hours" /><Text value=":" /><GameData data="minutes" /><Text value=" " /><GameData data="ampm" /></Cell>
                    </Row>
                    <Row>
                        <Cell><GameData data="fps" /></Cell>
                    </Row>
                </Table>
            </Face>
        </Label>
    </Cockpit>
</Resource>
)aacockpit";

// the map alone (SHOW_MAP): the standard file's map, at the place cCockpitMinimapText puts in
char const sc_minimapHead[] = R"aacockpit(<?xml version="1.0" encoding="ISO-8859-1" standalone="no"?>
<!DOCTYPE Resource SYSTEM "cockpit.dtd">

<Resource type="aacockpit" name="minimap" version="0.0.1" author="Retrocycles" category="">
    <Cockpit version="0.0.1">
        <Map part="minimap">
)aacockpit";
char const sc_minimapTail[] = R"aacockpit(        </Map>
    </Cockpit>
</Resource>
)aacockpit";

cCockpitFile const sc_files[] = {
    { "Anonymous/standard-0.0.1.aacockpit.xml", sc_file0 },
    { "AATeam/classic.aacockpit.xml", sc_file1 },
};

}

cCockpitFile const *cCockpitFiles(int &count) {
    count = sizeof(sc_files) / sizeof(sc_files[0]);
    return sc_files;
}

char const *cCockpitDtd() {
    return sc_dtd;
}

char const *cCockpitMinimapName() {
    return "minimap";
}

std::string cCockpitMinimapText(float x, float y, float size) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << sc_minimapHead
         << "            <Position x=\"" << x << "\" y=\"" << y << "\" />\n"
         << "            <Size height=\"" << size << "\" width=\"" << size << "\" />\n"
         << sc_minimapTail;
    return text.str();
}
